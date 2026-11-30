#include "EndlessLevelComponent.h"
#include "Level0Scripting.h"
#include "Level0Json.h"
#include "../Render/RayTracing.h"
#include "../Player/FirstPersonControllerComponent.h"
#include "../Base/BaseBuilding.h"
#include "ClutterCatalog.h"
#include "SuburbHouses.h"
#include "SuburbProps.h"
#include "LevelCatalog.h"
#include "LevelCatalogMaterials.h"
#include "LevelRecipes.h"
#include <AtomLyIntegration/CommonFeatures/CoreLights/AreaLightBus.h>
#include <AtomLyIntegration/CommonFeatures/Material/MaterialComponentBus.h>
#include <AtomLyIntegration/CommonFeatures/Material/MaterialComponentConstants.h>
#include <AtomLyIntegration/CommonFeatures/Mesh/MeshComponentBus.h>
#include <AtomLyIntegration/CommonFeatures/Mesh/MeshComponentConstants.h>
#include <AtomLyIntegration/CommonFeatures/CoreLights/DirectionalLightBus.h>
#include <AtomLyIntegration/CommonFeatures/ImageBasedLights/ImageBasedLightComponentBus.h>
#include <AtomLyIntegration/CommonFeatures/PostProcess/ExposureControl/ExposureControlBus.h>
#include <AtomLyIntegration/CommonFeatures/ScreenSpace/DeferredFogBus.h>
#include <AtomLyIntegration/CommonFeatures/SkyBox/HDRiSkyboxBus.h>
#include <AzCore/Component/ComponentApplicationBus.h>
#include <AzCore/Component/Entity.h>
#include <MiniAudio/MiniAudioPlaybackBus.h>
#include <MiniAudio/SoundAsset.h>

#include <AzCore/Asset/AssetManager.h>
#include <AzFramework/Entity/GameEntityContextBus.h>
#include <AzCore/Console/IConsole.h>
#include <AzCore/Asset/AssetManagerBus.h>
#include <AzCore/Component/NonUniformScaleBus.h>
#include <AzCore/Component/TransformBus.h>
#include <AzCore/Math/MathUtils.h>
#include <AzCore/Math/Quaternion.h>
#include <AzCore/Math/Transform.h>
#include <AzCore/Serialization/EditContext.h>
#include <AzCore/Serialization/SerializeContext.h>
#include <AzCore/Settings/SettingsRegistry.h>
#include <AzCore/std/sort.h>
#include <AzCore/std/algorithm.h>
#include <AzCore/std/chrono/chrono.h>
#include <AzFramework/Components/NonUniformScaleComponent.h>
#include <AzFramework/Components/TransformComponent.h>
#include <AzFramework/Entity/EntityDebugDisplayBus.h>

#include <cctype>
#include <cmath>
#include <AzCore/Console/IConsole.h>
#include <AzFramework/Physics/Common/PhysicsSceneQueries.h>
#include <AzFramework/Physics/PhysicsScene.h>
#include <AzFramework/Physics/Configuration/StaticRigidBodyConfiguration.h>
#include <AzFramework/Physics/ShapeConfiguration.h>
#include <AzFramework/Physics/Shape.h>
#include <cstdlib>

namespace NoclipProtocol
{
    //! The O3DE level that plays catalog level N: Levels 0-2 their own, outdoor ones Outdoors, the rest Backrooms.
    static AZStd::string LevelFileFor(int number)
    {
        if (number <= 2)
        {
            return AZStd::string::format("Level%d", AZStd::max(number, 0));
        }
        return Catalog::Levels[AZStd::min(number, Catalog::LevelCount - 1)].m_layout == 3 ? AZStd::string("Outdoors") : AZStd::string("Backrooms");
    }

    void EndlessLevelComponent::Reflect(AZ::ReflectContext* context)
    {
        Level0::ReflectScripting(context);

        if (auto serialize = azrtti_cast<AZ::SerializeContext*>(context))
        {
            serialize->Class<EndlessLevelComponent, AZ::Component>()
                ->Version(2)
                ->Field("FollowEntity", &EndlessLevelComponent::m_followEntity)
                ->Field("Seed", &EndlessLevelComponent::m_seed)
                ->Field("RandomSeedEachRun", &EndlessLevelComponent::m_randomSeedEachRun)
                ->Field("LoadRadius", &EndlessLevelComponent::m_loadRadius)
                ->Field("UnloadRadius", &EndlessLevelComponent::m_unloadRadius)
                ->Field("ChunksPerFrame", &EndlessLevelComponent::m_chunksPerFrame)
                ->Field("ChunkCells", &EndlessLevelComponent::m_chunkCellsField)
                ->Field("LightFraction", &EndlessLevelComponent::m_lightFractionField)
                ->Field("OpenFraction", &EndlessLevelComponent::m_openFractionField)
                ->Field("DarkZoneShare", &EndlessLevelComponent::m_darkZoneShareField)
                ->Field("DecalChance", &EndlessLevelComponent::m_decalChanceField)
                ->Field("WorkingLights", &EndlessLevelComponent::m_workingLightsField)
                ->Field("WorkingLightsRayTraced", &EndlessLevelComponent::m_workingLightsRayTracedField)
                ->Field("HumShare", &EndlessLevelComponent::m_humShareField)
                ->Field("Style", &EndlessLevelComponent::m_styleField)
                ->Field("PropPrefab", &EndlessLevelComponent::m_propPrefab)
                ->Field("NoclipPrefab", &EndlessLevelComponent::m_noclipPrefab)
                ->Field("FramePrefab", &EndlessLevelComponent::m_framePrefab)
                ->Field("MainMenu", &EndlessLevelComponent::m_mainMenu)
                ->Field("Outdoor", &EndlessLevelComponent::m_outdoorLevel)
                ->Field("ScreenPrefab", &EndlessLevelComponent::m_screenPrefab)
                ->Field("NoclipTarget", &EndlessLevelComponent::m_noclipTarget)
                ->Field("EnablePillars", &EndlessLevelComponent::m_enablePillars)
                ->Field("EnableLightBulbs", &EndlessLevelComponent::m_enableLightBulbs)
                ->Field("EnableFlicker", &EndlessLevelComponent::m_enableFlicker)
                ->Field("EnableDeadLights", &EndlessLevelComponent::m_enableDeadLights)
                ->Field("EnableStains", &EndlessLevelComponent::m_enableStains)
                ->Field("WallPrefab", &EndlessLevelComponent::m_wallPrefab)
                ->Field("PillarPrefab", &EndlessLevelComponent::m_pillarPrefab)
                ->Field("FloorPrefab", &EndlessLevelComponent::m_floorPrefab)
                ->Field("CeilingPrefab", &EndlessLevelComponent::m_ceilingPrefab)
                ->Field("LightPrefab", &EndlessLevelComponent::m_lightPrefab)
                ->Field("LightFlickerPrefab", &EndlessLevelComponent::m_lightFlickerPrefab)
                ->Field("LightDeadPrefab", &EndlessLevelComponent::m_lightDeadPrefab)
                ->Field("DecalWetPrefab", &EndlessLevelComponent::m_decalWetPrefab)
                ->Field("DecalMoldPrefab", &EndlessLevelComponent::m_decalMoldPrefab)
                ->Field("DecalWornPrefab", &EndlessLevelComponent::m_decalWornPrefab)
                ->Field("LightDyingPrefab", &EndlessLevelComponent::m_lightDyingPrefab)
                ->Field("EnableDyingLights", &EndlessLevelComponent::m_enableDyingLights)
                ->Field("RoomChance", &EndlessLevelComponent::m_roomChanceField)
                ->Field("PillarChance", &EndlessLevelComponent::m_pillarChanceField)
                ->Field("SpawnRoomRadius", &EndlessLevelComponent::m_spawnRoomRadiusField)
                ->Field("DarkZoneScale", &EndlessLevelComponent::m_darkZoneScaleField)
                ->Field("EnableRoomShifting", &EndlessLevelComponent::m_enableRoomShifting);

            if (auto edit = serialize->GetEditContext())
            {
                edit->Class<EndlessLevelComponent>("Endless Level", "Generates endless Level 0 rooms around the player while playing")
                    ->ClassElement(AZ::Edit::ClassElements::EditorData, "")
                    ->Attribute(AZ::Edit::Attributes::Category, "Noclip Protocol")
                    ->Attribute(AZ::Edit::Attributes::AppearsInAddComponentMenu, AZ_CRC_CE("Game"))
                    ->Attribute(AZ::Edit::Attributes::AutoExpand, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_followEntity, "Follow entity",
                        "Rooms are generated around this entity (the Player)")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_randomSeedEachRun, "Random seed each run",
                        "A new world every time you play")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_seed, "Seed",
                        "World seed when not random; the same seed always makes the same world")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_loadRadius, "Load radius",
                        "Chunks around the player that always exist (1 = 3x3 chunks)")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_unloadRadius, "Unload radius",
                        "Chunks farther than this are removed")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_chunksPerFrame, "Chunks per frame",
                        "How many new chunks may be built in one frame")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_chunkCellsField, "Rooms per chunk side",
                        "Each room is 4 x 4 m")
                    ->DataElement(AZ::Edit::UIHandlers::Slider, &EndlessLevelComponent::m_lightFractionField, "Lit rooms",
                        "Share of rooms with a ceiling light; the rest are dark")
                        ->Attribute(AZ::Edit::Attributes::Min, 0.0f)
                        ->Attribute(AZ::Edit::Attributes::Max, 1.0f)
                    ->DataElement(AZ::Edit::UIHandlers::Slider, &EndlessLevelComponent::m_openFractionField, "Openness",
                        "Share of maze walls knocked out (higher = more open)")
                        ->Attribute(AZ::Edit::Attributes::Min, 0.0f)
                        ->Attribute(AZ::Edit::Attributes::Max, 1.0f)
                    ->DataElement(AZ::Edit::UIHandlers::Slider, &EndlessLevelComponent::m_roomChanceField, "Open room chance",
                        "Chance a chunk gets one big open room")
                        ->Attribute(AZ::Edit::Attributes::Min, 0.0f)
                        ->Attribute(AZ::Edit::Attributes::Max, 1.0f)
                    ->DataElement(AZ::Edit::UIHandlers::Slider, &EndlessLevelComponent::m_pillarChanceField, "Pillar chance",
                        "Chance of a pillar on an open corner")
                        ->Attribute(AZ::Edit::Attributes::Min, 0.0f)
                        ->Attribute(AZ::Edit::Attributes::Max, 1.0f)
                    ->DataElement(AZ::Edit::UIHandlers::Slider, &EndlessLevelComponent::m_spawnRoomRadiusField, "Forward base size",
                        "Spawn room: cells each way from the middle (2 = 20 x 20 m, 3 = 28 x 28 m)")
                        ->Attribute(AZ::Edit::Attributes::Min, 0)
                        ->Attribute(AZ::Edit::Attributes::Max, 5)
                    ->DataElement(AZ::Edit::UIHandlers::Slider, &EndlessLevelComponent::m_darkZoneShareField, "Darkness",
                        "Share of the world inside dark zones (dead or missing lights)")
                        ->Attribute(AZ::Edit::Attributes::Min, 0.0f)
                        ->Attribute(AZ::Edit::Attributes::Max, 1.0f)
                    ->DataElement(AZ::Edit::UIHandlers::Slider, &EndlessLevelComponent::m_workingLightsField, "Working lights",
                        "Share of lights outside dark zones that work (the rest die, flicker, are dead or missing)")
                        ->Attribute(AZ::Edit::Attributes::Min, 0.05f)
                        ->Attribute(AZ::Edit::Attributes::Max, 0.9f)
                    ->DataElement(AZ::Edit::UIHandlers::Slider, &EndlessLevelComponent::m_workingLightsRayTracedField,
                        "Working lights (ray traced)", "Used instead when ray-traced bounce light is on: bounced light brightens rooms, so fewer lights work")
                        ->Attribute(AZ::Edit::Attributes::Min, 0.05f)
                        ->Attribute(AZ::Edit::Attributes::Max, 0.9f)
                    ->DataElement(AZ::Edit::UIHandlers::Slider, &EndlessLevelComponent::m_styleField, "Level",
                        "Which level this generates: 0 = yellow rooms, 1 = concrete warehouse, 2 = pipe tunnels, 3 = the intro facility (Sublevel 4), 4 = a catalog level (Levels 3-183, picked by /NoclipProtocol/Level/Number)")
                        ->Attribute(AZ::Edit::Attributes::Min, 0)
                        ->Attribute(AZ::Edit::Attributes::Max, 4)
                    ->DataElement(AZ::Edit::UIHandlers::Slider, &EndlessLevelComponent::m_humShareField, "Humming lights",
                        "Share of working lights that hum (flickering ones always buzz while lit)")
                        ->Attribute(AZ::Edit::Attributes::Min, 0.0f)
                        ->Attribute(AZ::Edit::Attributes::Max, 1.0f)
                    ->DataElement(AZ::Edit::UIHandlers::Slider, &EndlessLevelComponent::m_darkZoneScaleField, "Dark zone size",
                        "About how many cells across a dark zone is")
                        ->Attribute(AZ::Edit::Attributes::Min, 1.0f)
                        ->Attribute(AZ::Edit::Attributes::Max, 8.0f)
                    ->DataElement(AZ::Edit::UIHandlers::Slider, &EndlessLevelComponent::m_decalChanceField, "Stains",
                        "Chance a room gets a wet spot, worn patch or mold")
                        ->Attribute(AZ::Edit::Attributes::Min, 0.0f)
                        ->Attribute(AZ::Edit::Attributes::Max, 1.0f)
                    ->ClassElement(AZ::Edit::ClassElements::Group, "Features")
                        ->Attribute(AZ::Edit::Attributes::AutoExpand, true)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_enablePillars, "Pillars", "")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_enableLightBulbs, "Light bulbs",
                        "Real lights in working fixtures (off = glowing panels only)")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_enableFlicker, "Flickering lights", "")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_enableDeadLights, "Dead lights", "")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_enableStains, "Stains", "")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_enableDyingLights, "Dying lights", "Lights that go out when you walk under them")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_enableRoomShifting, "Room shifting (soon)",
                        "Rooms that rearrange when nobody is looking. Not built yet.")
                        ->Attribute(AZ::Edit::Attributes::ReadOnly, true)
                    ->ClassElement(AZ::Edit::ClassElements::Group, "Tile pieces")
                        ->Attribute(AZ::Edit::Attributes::AutoExpand, false)
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_wallPrefab, "Wall", "Spawnable product path")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_pillarPrefab, "Pillar", "Spawnable product path")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_floorPrefab, "Floor", "Spawnable product path")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_ceilingPrefab, "Ceiling", "Spawnable product path")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_lightPrefab, "Light", "Spawnable product path")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_lightFlickerPrefab, "Flickering light", "Spawnable product path")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_lightDeadPrefab, "Dead light", "Spawnable product path")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_decalWetPrefab, "Wet spot", "Spawnable product path")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_decalMoldPrefab, "Mold", "Spawnable product path")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_decalWornPrefab, "Worn patch", "Spawnable product path")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_lightDyingPrefab, "Dying light", "Spawnable product path")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_propPrefab, "Prop", "Spawnable product path: Level 1 crate, Level 2 pipe (empty = none)")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_noclipPrefab, "Noclip spot", "Spawnable product path (empty = no noclip spots)")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_mainMenu, "Main menu",
                        "This level is the main menu's backdrop: the player stays put and the HUD shows the main menu")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_framePrefab, "Breach frame", "Spawnable product path: Breach 4-A's hazard frame (empty = none)")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_screenPrefab, "Terminal screen", "Spawnable product path (empty = none)")
                    ->DataElement(AZ::Edit::UIHandlers::Default, &EndlessLevelComponent::m_noclipTarget, "Noclip leads to",
                        "Level a noclip spot drops you into (empty = the next level: 0 -> 1 -> 2 -> 0)");
            }
        }
    }

    void EndlessLevelComponent::GetProvidedServices(AZ::ComponentDescriptor::DependencyArrayType& provided)
    {
        provided.push_back(AZ_CRC_CE("NoclipEndlessLevelService"));
    }

    AZ::u64 EndlessLevelComponent::Key(int x, int y)
    {
        return (static_cast<AZ::u64>(static_cast<AZ::u32>(x)) << 32) | static_cast<AZ::u32>(y);
    }

    namespace
    {
        // noclip_shift: rearrange every chunk the player can't see right now (testing the low-sanity shifts).
        void NoclipShift([[maybe_unused]] const AZ::ConsoleCommandContainer& arguments)
        {
            if (auto* registry = AZ::SettingsRegistry::Get())
            {
                registry->Set("/NoclipProtocol/Level0/ForceShift", true);
            }
        }
        AZ_CONSOLEFREEFUNC("noclip_shift", NoclipShift, AZ::ConsoleFunctorFlags::Null,
            "Rearrange every chunk out of the player's sight now (what low sanity does, one chunk at a time)");

        // noclip_clutter 0/1: hide or show the clutter (rebuilds the loaded chunks; for testing).
        void NoclipClutter(const AZ::ConsoleCommandContainer& arguments)
        {
            if (auto* registry = AZ::SettingsRegistry::Get())
            {
                registry->Set("/NoclipProtocol/Level0/ClutterOff", !arguments.empty() && arguments[0] == "0");
            }
        }
        AZ_CONSOLEFREEFUNC("noclip_clutter", NoclipClutter, AZ::ConsoleFunctorFlags::Null, "noclip_clutter 0 hides the clutter, 1 shows it");

        // Testing the forward base (DEV BUILD).
        int ArgInt(const AZ::ConsoleCommandContainer& arguments, size_t i, int fallback)
        {
            return i < arguments.size() ? std::atoi(AZStd::string(arguments[i]).c_str()) : fallback;
        }
        float ArgFloat(const AZ::ConsoleCommandContainer& arguments, size_t i, float fallback)
        {
            return i < arguments.size() ? static_cast<float>(std::atof(AZStd::string(arguments[i]).c_str())) : fallback;
        }
        // base_give scrap wire fuel docs samples rp: adds to the base's storage.
        void BaseGive(const AZ::ConsoleCommandContainer& arguments)
        {
            Base::State& base = Base::Get();
            base.m_scrap += ArgInt(arguments, 0, 50);
            base.m_wire += ArgInt(arguments, 1, 30);
            base.m_fuel += ArgInt(arguments, 2, 5);
            base.m_docs += ArgInt(arguments, 3, 0);
            base.m_samples += ArgInt(arguments, 4, 0);
            base.m_rp += ArgInt(arguments, 5, 0);
        }
        AZ_CONSOLEFREEFUNC("base_give", BaseGive, AZ::ConsoleFunctorFlags::Null, "base_give scrap wire fuel docs samples rp (testing)");
        // base_place kind x y [yaw degrees]: puts a piece up without the checks or the cost.
        void BasePlace(const AZ::ConsoleCommandContainer& arguments)
        {
            Base::Request request{ true, static_cast<Base::Kind>(AZStd::clamp(ArgInt(arguments, 0, 0), 0, Base::KindCount - 1)), ArgFloat(arguments, 1, 0.0f),
                                   ArgFloat(arguments, 2, 0.0f), AZ::DegToRad(ArgFloat(arguments, 3, 0.0f)) };
            request.m_restore = true;
            Base::Get().m_requests.push_back(request);
        }
        AZ_CONSOLEFREEFUNC("base_place", BasePlace, AZ::ConsoleFunctorFlags::Null, "base_place kind x y [yaw] (testing: no checks, no cost)");
        // base_clear: takes every piece down (no refund).
        void BaseClear([[maybe_unused]] const AZ::ConsoleCommandContainer& arguments)
        {
            Base::State& base = Base::Get();
            for (const Base::Placed& p : base.m_placed)
            {
                base.m_requests.push_back(Base::Request{ false, p.m_kind, p.m_x, p.m_y, 0.0f });
            }
        }
        AZ_CONSOLEFREEFUNC("base_clear", BaseClear, AZ::ConsoleFunctorFlags::Null, "base_clear takes every piece down (testing)");
        // base_research 0/1/2: finishes Power II (1), Storage II too (2), and 3 adds Weapons I.
        void BaseResearch(const AZ::ConsoleCommandContainer& arguments)
        {
            Base::State& base = Base::Get();
            const int level = ArgInt(arguments, 0, 2);
            base.m_studied[0][0] = level >= 1 ? 12 : 0;
            base.m_studied[1][0] = level >= 2 ? 8 : 0;
            base.m_studied[1][1] = level >= 2 ? 2 : 0;
            base.m_weaponsI = level >= 3;
        }
        AZ_CONSOLEFREEFUNC("base_research", BaseResearch, AZ::ConsoleFunctorFlags::Null, "base_research 0-3 (testing)");
        // base_deliver: the next delivery comes now.
        void BaseDeliver([[maybe_unused]] const AZ::ConsoleCommandContainer& arguments)
        {
            Base::State& base = Base::Get();
            if (!base.m_deliveries.empty())
            {
                base.m_deliveries.front().m_left = 0.0f;
            }
        }
        AZ_CONSOLEFREEFUNC("base_deliver", BaseDeliver, AZ::ConsoleFunctorFlags::Null, "base_deliver brings the next Foundation crate now (testing)");

        // noclip_cross: arrive in Level 0 as if through Breach 4-A (testing what the crossing does, without walking it).
        void NoclipCross([[maybe_unused]] const AZ::ConsoleCommandContainer& arguments)
        {
            if (auto* registry = AZ::SettingsRegistry::Get())
            {
                registry->Set("/NoclipProtocol/Level/Arrived", AZStd::string("breach"));
            }
            AZ::TickBus::QueueFunction([]()
            {
                if (auto* console = AZ::Interface<AZ::IConsole>::Get())
                {
                    console->PerformCommand("LoadLevel levels/level0/level0.spawnable");
                }
            });
        }
        // exit_go [door|stairs|water]: in front of the nearest way on of that kind (testing, screenshots).
        int s_exitGo = -2;
        void ExitGo(const AZ::ConsoleCommandContainer& arguments)
        {
            const AZStd::string kind = arguments.empty() ? AZStd::string() : AZStd::string(arguments[0]);
            s_exitGo = kind == "door" ? 0 : kind == "stairs" ? 1 : kind == "water" ? 2 : -1;
        }
        AZ_CONSOLEFREEFUNC("exit_go", ExitGo, AZ::ConsoleFunctorFlags::Null, "exit_go [door|stairs|water]: stand in front of the nearest one (testing)");
        // blackout_now: Level 1's Flickering, starting now (testing, screenshots).
        bool s_blackoutNow = false;
        void BlackoutNow([[maybe_unused]] const AZ::ConsoleCommandContainer& arguments)
        {
            s_blackoutNow = true;
        }
        AZ_CONSOLEFREEFUNC("blackout_now", BlackoutNow, AZ::ConsoleFunctorFlags::Null, "blackout_now: Level 1's Flickering, now (testing)");
        // level0_zone N: to the nearest of Level 0's sub-areas of that kind (1 Pillars, 2 Arches, 3 Holes, 4 Blackout
        // Zone, 5 Red Room; testing, screenshots).
        int s_zoneGo = 0;
        void Level0ZoneGo(const AZ::ConsoleCommandContainer& arguments)
        {
            s_zoneGo = arguments.empty() ? 0 : AZStd::stoi(AZStd::string(arguments[0]));
        }
        bool s_figureNow = false;
        void FigureNow([[maybe_unused]] const AZ::ConsoleCommandContainer& arguments)
        {
            s_figureNow = true;
        }
        AZ_CONSOLEFREEFUNC("figure_now", FigureNow, AZ::ConsoleFunctorFlags::Null, "figure_now: Level 0's dark figure, now (testing)");
        AZ_CONSOLEFREEFUNC("level0_zone", Level0ZoneGo, AZ::ConsoleFunctorFlags::Null, "level0_zone 1-5: to the nearest Pillars, Arches, Holes, Blackout Zone, Red Room (testing)");

        // level_go N: straight to catalog level N (0-99 the wiki's, 100 and up ours), as if you had noclipped into it (testing).
        void LevelGo(const AZ::ConsoleCommandContainer& arguments)
        {
            const int number = arguments.empty() ? 3 : AZStd::clamp(std::atoi(AZStd::string(arguments[0]).c_str()), 0, Catalog::LevelCount - 1);
            if (auto* registry = AZ::SettingsRegistry::Get())
            {
                registry->Set("/NoclipProtocol/Level/Number", static_cast<AZ::s64>(number));
                registry->Set("/NoclipProtocol/Level/Arrived", AZStd::string("noclip"));
            }
            AZ::TickBus::QueueFunction([number]()
            {
                if (auto* console = AZ::Interface<AZ::IConsole>::Get())
                {
                    console->PerformCommand(AZStd::string::format("LoadLevel %s", LevelFileFor(number).c_str()).c_str());
                }
            });
        }
        AZ_CONSOLEFREEFUNC("level_go", LevelGo, AZ::ConsoleFunctorFlags::Null, "level_go N goes straight to catalog level N (0-99 the wiki's levels, 100-183 ours) (testing)");

        AZ_CONSOLEFREEFUNC("noclip_cross", NoclipCross, AZ::ConsoleFunctorFlags::Null, "noclip_cross arrives in Level 0 as if through Breach 4-A (testing)");
    } // namespace

    namespace
    {
        AZStd::vector<EndlessLevelComponent*>& LiveLevels()
        {
            static AZStd::vector<EndlessLevelComponent*> levels;
            return levels;
        }
    }

    bool EndlessLevelComponent::WaterAt(const AZ::Vector3& at, float& surface)
    {
        for (EndlessLevelComponent* level : LiveLevels())
        {
            if (level->m_chunks.empty())
            {
                continue;
            }
            int cx = 0, cy = 0;
            Level0::WorldToChunk(level->m_settings, at.GetX(), at.GetY(), cx, cy);
            auto it = level->m_chunks.find(Key(cx, cy));
            if (it == level->m_chunks.end())
            {
                continue;
            }
            for (const Level0::Box& w : it->second.m_water)
            {
                if (std::fabs(at.GetX() - w.m_cx) <= w.m_sx * 0.5f && std::fabs(at.GetY() - w.m_cy) <= w.m_sy * 0.5f &&
                    at.GetZ() <= w.m_cz + w.m_sz * 0.5f && at.GetZ() >= w.m_cz - w.m_sz * 0.5f - 0.5f)
                {
                    surface = w.m_cz + w.m_sz * 0.5f;
                    return true;
                }
            }
        }
        return false;
    }

    AZ::Vector3 EndlessLevelComponent::KeepOutOfSolids(const AZ::Vector3& at, float radius, float height)
    {
        AZ::Vector3 p = at;
        for (EndlessLevelComponent* level : LiveLevels())
        {
            if (level->m_chunks.empty())
            {
                continue;
            }
            int cx = 0, cy = 0;
            Level0::WorldToChunk(level->m_settings, p.GetX(), p.GetY(), cx, cy);
            for (int pass = 0; pass < 3; ++pass)
            {
                bool moved = false;
                for (int dy = -1; dy <= 1; ++dy)
                {
                    for (int dx = -1; dx <= 1; ++dx)
                    {
                        auto it = level->m_chunks.find(Key(cx + dx, cy + dy));
                        if (it == level->m_chunks.end())
                        {
                            continue;
                        }
                        for (const Level0::Box& b : it->second.m_solids)
                        {
                            // Only what's at body height (not pipes over its head, not a kerb it steps over).
                            const float bottom = b.m_cz - b.m_sz * 0.5f, top = b.m_cz + b.m_sz * 0.5f;
                            if (top < p.GetZ() + 0.3f || bottom > p.GetZ() + height)
                            {
                                continue;
                            }
                            const float hx = b.m_sx * 0.5f, hy = b.m_sy * 0.5f;
                            const float qx = AZStd::clamp(p.GetX(), b.m_cx - hx, b.m_cx + hx);
                            const float qy = AZStd::clamp(p.GetY(), b.m_cy - hy, b.m_cy + hy);
                            const float ox = p.GetX() - qx, oy = p.GetY() - qy;
                            const float d2 = ox * ox + oy * oy;
                            if (d2 >= radius * radius)
                            {
                                continue;
                            }
                            if (d2 > 1.0e-8f)
                            {
                                const float d = std::sqrt(d2);
                                p.SetX(p.GetX() + ox / d * (radius - d));
                                p.SetY(p.GetY() + oy / d * (radius - d));
                            }
                            else
                            {
                                // Its middle is inside the box: out by the shortest way.
                                const float left = p.GetX() - (b.m_cx - hx), right = (b.m_cx + hx) - p.GetX();
                                const float down = p.GetY() - (b.m_cy - hy), up = (b.m_cy + hy) - p.GetY();
                                const float best = AZStd::min(AZStd::min(left, right), AZStd::min(down, up));
                                if (best == left) p.SetX(b.m_cx - hx - radius);
                                else if (best == right) p.SetX(b.m_cx + hx + radius);
                                else if (best == down) p.SetY(b.m_cy - hy - radius);
                                else p.SetY(b.m_cy + hy + radius);
                            }
                            moved = true;
                        }
                    }
                }
                if (!moved)
                {
                    break;
                }
            }
        }
        return p;
    }

    float EndlessLevelComponent::RaySolids(const AZ::Vector3& from, const AZ::Vector3& direction, float distance)
    {
        float best = distance;
        const float dx = direction.GetX(), dy = direction.GetY();
        for (EndlessLevelComponent* level : LiveLevels())
        {
            for (const auto& [key, chunk] : level->m_chunks)
            {
                for (const Level0::Box& b : chunk.m_solids)
                {
                    if (from.GetZ() < b.m_cz - b.m_sz * 0.5f || from.GetZ() > b.m_cz + b.m_sz * 0.5f)
                    {
                        continue;
                    }
                    // Slab test on the box's footprint.
                    float t0 = 0.0f, t1 = best;
                    const float lo[2] = { b.m_cx - b.m_sx * 0.5f, b.m_cy - b.m_sy * 0.5f };
                    const float hi[2] = { b.m_cx + b.m_sx * 0.5f, b.m_cy + b.m_sy * 0.5f };
                    const float o[2] = { from.GetX(), from.GetY() };
                    const float d[2] = { dx, dy };
                    bool hit = true;
                    for (int a = 0; a < 2 && hit; ++a)
                    {
                        if (std::fabs(d[a]) < 1.0e-6f)
                        {
                            hit = o[a] >= lo[a] && o[a] <= hi[a];
                            continue;
                        }
                        float ta = (lo[a] - o[a]) / d[a], tb = (hi[a] - o[a]) / d[a];
                        if (ta > tb) AZStd::swap(ta, tb);
                        t0 = AZStd::max(t0, ta);
                        t1 = AZStd::min(t1, tb);
                        hit = t0 <= t1;
                    }
                    if (hit && t0 < best)
                    {
                        best = t0;
                    }
                }
            }
        }
        return best;
    }

    void EndlessLevelComponent::AddSolidBodies(Chunk& chunk)
    {
        auto* scenes = AZ::Interface<AzPhysics::SceneInterface>::Get();
        const AzPhysics::SceneHandle scene = scenes ? scenes->GetSceneHandle(AzPhysics::DefaultPhysicsSceneName) : AzPhysics::InvalidSceneHandle;
        if (scene == AzPhysics::InvalidSceneHandle)
        {
            return;
        }
        auto collider = AZStd::make_shared<Physics::ColliderConfiguration>();
        chunk.m_solidBodies.reserve(chunk.m_solids.size() + chunk.m_walkables.size());
        AZStd::vector<Level0::Box> bodies(chunk.m_solids.begin(), chunk.m_solids.end());
        bodies.insert(bodies.end(), chunk.m_walkables.begin(), chunk.m_walkables.end());
        for (const Level0::Box& b : bodies)
        {
            if (b.m_sx <= 0.001f || b.m_sy <= 0.001f || b.m_sz <= 0.001f)
            {
                continue; // a flat or inside-out box makes a body with no shape
            }
            AzPhysics::StaticRigidBodyConfiguration body;
            body.m_debugName = "LevelSolid";
            body.m_position = AZ::Vector3(b.m_cx, b.m_cy, b.m_cz);
            body.m_colliderAndShapeData = AzPhysics::ShapeColliderPair(collider,
                AZStd::make_shared<Physics::BoxShapeConfiguration>(AZ::Vector3(b.m_sx, b.m_sy, b.m_sz)));
            const AzPhysics::SimulatedBodyHandle handle = scenes->AddSimulatedBody(scene, &body);
            if (handle != AzPhysics::InvalidSimulatedBodyHandle)
            {
                chunk.m_solidBodies.push_back(handle);
            }
        }
    }

    void EndlessLevelComponent::RemoveSolidBodies(Chunk& chunk)
    {
        auto* scenes = AZ::Interface<AzPhysics::SceneInterface>::Get();
        const AzPhysics::SceneHandle scene = scenes ? scenes->GetSceneHandle(AzPhysics::DefaultPhysicsSceneName) : AzPhysics::InvalidSceneHandle;
        if (scene != AzPhysics::InvalidSceneHandle)
        {
            for (AzPhysics::SimulatedBodyHandle& handle : chunk.m_solidBodies)
            {
                scenes->RemoveSimulatedBody(scene, handle);
            }
        }
        chunk.m_solidBodies.clear();
    }

    void EndlessLevelComponent::WallCheck()
    {
        auto* scenes = AZ::Interface<AzPhysics::SceneInterface>::Get();
        const AzPhysics::SceneHandle scene = scenes ? scenes->GetSceneHandle(AzPhysics::DefaultPhysicsSceneName) : AzPhysics::InvalidSceneHandle;
        if (scene == AzPhysics::InvalidSceneHandle)
        {
            return;
        }
        int walls = 0, missing = 0, chunks = 0;
        for (EndlessLevelComponent* level : LiveLevels())
        {
            chunks += static_cast<int>(level->m_chunks.size());
            for (const auto& [key, chunk] : level->m_chunks)
            {
                for (const Level0::Box& b : chunk.m_solids)
                {
                    ++walls;
                    // Both faces, near both ends and in the middle, low and high: a collider the wrong size or in the
                    // wrong place leaves part of the wall open, and that part counts as missing.
                    const bool alongX = b.m_sx >= b.m_sy;
                    const AZ::Vector3 across = alongX ? AZ::Vector3::CreateAxisY() : AZ::Vector3::CreateAxisX();
                    const AZ::Vector3 along = alongX ? AZ::Vector3::CreateAxisX() : AZ::Vector3::CreateAxisY();
                    const float half = (alongX ? b.m_sx : b.m_sy) * 0.5f;
                    const float off = (alongX ? b.m_sy : b.m_sx) * 0.5f + 0.6f;
                    const float bottom = b.m_cz - b.m_sz * 0.5f, top = b.m_cz + b.m_sz * 0.5f;
                    int open = 0;
                    AZ::Vector3 where = AZ::Vector3::CreateZero();
                    for (float t : { -0.4f, 0.0f, 0.4f })
                    {
                        for (float zf : { 0.15f, 0.5f, 0.85f })
                        {
                            for (float sideSign : { -1.0f, 1.0f })
                            {
                                const AZ::Vector3 face = AZ::Vector3(b.m_cx, b.m_cy, bottom + (top - bottom) * zf) + along * (t * 2.0f * half);
                                AzPhysics::RayCastRequest ray;
                                ray.m_start = face - across * (off * sideSign);
                                ray.m_direction = across * sideSign;
                                ray.m_distance = 1.0f;
                                ray.m_queryType = AzPhysics::SceneQuery::QueryType::Static;
                                if (!scenes->QueryScene(scene, &ray))
                                {
                                    ++open;
                                    where = face;
                                }
                            }
                        }
                    }
                    if (open > 0)
                    {
                        if (++missing <= 12)
                        {
                            AZ_Printf("Noclip", "wall_check: box at %.1f %.1f (%.2f x %.2f x %.2f, chunk %d %d) open at %d of 18 points, e.g. %.1f %.1f %.1f",
                                b.m_cx, b.m_cy, b.m_sx, b.m_sy, b.m_sz, chunk.m_x, chunk.m_y, open, where.GetX(), where.GetY(), where.GetZ());
                        }
                    }
                }
            }
        }
        AZ_Printf("Noclip", "wall_check: %d of %d wall boxes have a gap in their collider (%d chunks loaded)", missing, walls, chunks);
    }

    namespace
    {
        void WallCheckCommand([[maybe_unused]] const AZ::ConsoleCommandContainer& arguments)
        {
            EndlessLevelComponent::WallCheck();
        }
        AZ_CONSOLEFREEFUNC("wall_check", WallCheckCommand, AZ::ConsoleFunctorFlags::Null, "wall_check: which wall boxes have no working collider (testing)");
    }

    AZ::Vector3 EndlessLevelComponent::MoveThroughSolids(const AZ::Vector3& from, const AZ::Vector3& to, float radius, float height)
    {
        // Steps no longer than a third of the body's width, so it can never skip over a wall (20 cm thick) between two.
        const AZ::Vector3 delta = to - from;
        const float length = AZ::Vector3(delta.GetX(), delta.GetY(), 0.0f).GetLength();
        const float stepLength = AZStd::max(0.05f, radius * 0.33f);
        const int steps = AZStd::clamp(static_cast<int>(std::ceil(length / stepLength)), 1, 200);
        AZ::Vector3 p = KeepOutOfSolids(from, radius, height);
        for (int i = 0; i < steps; ++i)
        {
            p += delta / static_cast<float>(steps);
            p = KeepOutOfSolids(p, radius, height);
        }
        return p;
    }

    void EndlessLevelComponent::Activate()
    {
        LiveLevels().push_back(this);
        m_chunkShifts.clear();
        m_shiftClock = 0.0f;
        m_shiftsDone = 0;
        m_settings.m_chunkCells = AZStd::max(2, m_chunkCellsField);
        m_settings.m_lightFraction = m_lightFractionField;
        m_settings.m_openFraction = m_openFractionField;
        m_settings.m_darkZoneShare = m_darkZoneShareField;
        const bool rayTraced = RayTracing::IsOn();
        m_settings.m_workingLights = rayTraced ? m_workingLightsRayTracedField : m_workingLightsField;
        {
            double share = 0.6; // /NoclipProtocol/Graphics/LightShare: the share of lights left on, every level
            if (auto* registry = AZ::SettingsRegistry::Get())
            {
                registry->Get(share, "/NoclipProtocol/Graphics/LightShare");
            }
            m_settings.m_lightShare = static_cast<float>(share);
        }
        AZ_Printf("NoclipProtocol", "Level 0 lights: ray tracing %s, %.0f%% of lit-area lights work", rayTraced ? "on" : "off",
            m_settings.m_workingLights * 100.0f);
        m_settings.m_decalChance = m_decalChanceField;
        m_settings.m_roomChance = m_roomChanceField;
        m_settings.m_pillarChance = m_pillarChanceField;
        m_settings.m_spawnRoomRadius = AZStd::clamp(m_spawnRoomRadiusField, 0, 5);
        m_settings.m_darkZoneScale = AZStd::max(1.0f, m_darkZoneScaleField);
        m_settings.m_seed = m_seed;
        m_settings.m_style = m_styleField;
        m_settings.m_catalog = -1;
        Level0::ApplyStyle(m_settings);
        m_outdoorSet = false;
        m_outdoorTries = 0.0f;
        m_underwaterFog = false;
        if (m_styleField == 4)
        {
            SetUpCatalogLevel();
            if (IsOutdoors() != m_outdoorLevel)
            {
                // Arrived in the wrong one of the two (CONTINUE knows the number, not the level): load the right one.
                const AZStd::string right = LevelFileFor(m_settings.m_catalog);
                AZ::TickBus::QueueFunction([right]()
                {
                    if (auto* console = AZ::Interface<AZ::IConsole>::Get())
                    {
                        console->PerformCommand(AZStd::string::format("LoadLevel %s", right.c_str()).c_str());
                    }
                });
            }
        }
        if (auto* registry = AZ::SettingsRegistry::Get())
        {
            registry->Get(m_shiftsSeen, "/NoclipProtocol/Level0/Shifts");
        }
        if (m_randomSeedEachRun)
        {
            const auto now = AZStd::chrono::steady_clock::now().time_since_epoch().count();
            m_settings.m_seed = static_cast<AZ::u64>(now) ^ (static_cast<AZ::u64>(reinterpret_cast<uintptr_t>(this)) << 17);
        }
        // "Walk it in Play" from the Hearth Engine Level Generator: the game is started with the settings on screen,
        // as "key=value;..." in /NoclipProtocol/Level0/Override, so you walk exactly the map you were looking at.
        if (auto* registry = AZ::SettingsRegistry::Get())
        {
            AZStd::string overrideText;
            if (m_settings.m_style != 3 && registry->Get(overrideText, "/NoclipProtocol/Level0/Override") && !overrideText.empty())
            {
                Level0::ApplySettingsText(m_settings, std::string(overrideText.c_str()));
                const std::string text(overrideText.c_str());
                auto flag = [&text](const char* key, bool current)
                {
                    const std::string needle = std::string(key) + "=";
                    const size_t at = text.find(needle);
                    return at == std::string::npos ? current : text[at + needle.size()] != '0';
                };
                m_enableFlicker = flag("enableFlicker", m_enableFlicker);
                m_enableDyingLights = flag("enableDying", m_enableDyingLights);
                AZ_Printf("NoclipProtocol", "Level 0 settings from the Level Generator: %s", overrideText.c_str());
            }
        }
        AZ_Printf("NoclipProtocol", "Endless Level 0 seed: %llu", static_cast<unsigned long long>(m_settings.m_seed));
        if (auto* registry = AZ::SettingsRegistry::Get())
        {
            static const char* const objectives[] = {
                "Establish the forward base",
                "Find a way through the warehouse",
                "Get through the tunnels",
                "Report to the briefing terminal",
            };
            const bool catalog = m_settings.m_catalog >= 0;
            registry->Set("/NoclipProtocol/Hud/game.objective",
                catalog ? AZStd::string("Survive, scavenge, find the way deeper") : AZStd::string(objectives[AZStd::clamp(m_settings.m_style, 0, 3)]));
            registry->Set("/NoclipProtocol/Hud/game.progress",
                AZStd::string(m_settings.m_style == 3 ? "Sublevel 4, briefing room"
                    : (m_settings.m_style == 0 && !catalog ? "Put up a Foundation beacon in the spawn room [TAB]" : "Look for a tear in the walls")));
            if (m_settings.m_style == 3)
            {
                registry->Set("/NoclipProtocol/Intro/Accepted", false); // every run of the intro starts with the briefing
            }
            registry->Set("/NoclipProtocol/Menu/Active", m_mainMenu);
            if (!m_mainMenu)
            {
                // Coming into Level 0 from the intro, through Breach 4-A (a one-way trip: no Backrooms level ever leads back):
                // the crossing has shaken you, so sanity starts at 75% (the player's vitals pick this up on their next tick).
                AZStd::string previous, arrived;
                registry->Get(previous, "/NoclipProtocol/Save/Level");
                registry->Get(arrived, "/NoclipProtocol/Level/Arrived");
                if (m_settings.m_style == 0 && m_settings.m_catalog < 0 && (arrived == "breach" || previous == "Intro"))
                {
                    registry->Set("/NoclipProtocol/Player/SanityStart", 0.75);
                }
                static const char* const levels[] = { "Level0", "Level1", "Level2", "Intro" };
                registry->Set("/NoclipProtocol/Save/Level", m_settings.m_catalog >= 0
                    ? AZStd::string::format("Backrooms:%d", m_settings.m_catalog) // CONTINUE comes back to this number
                    : AZStd::string(levels[AZStd::clamp(m_settings.m_style, 0, 3)]));
            }
        }

        m_assetsMissing = !LoadPieceAssets();
        m_announced = false;
        m_facedPlayer = false;
        m_noclipping = false;
        m_terminalPrompt = false;
        m_accepted = false;
        StartBuilding();
        AZ::TickBus::Handler::BusConnect();
    }

    void EndlessLevelComponent::Deactivate()
    {
        LiveLevels().erase(AZStd::remove(LiveLevels().begin(), LiveLevels().end(), this), LiveLevels().end());
        RemoveSkyDisc();
        RemoveWaterFx();
        AZ::TickBus::Handler::BusDisconnect();
        for (auto& [key, chunk] : m_chunks)
        {
            DespawnChunk(chunk);
        }
        m_chunks.clear();
        m_pendingHums.clear();
        m_statsShown.clear();
        if (m_buildEnabled)
        {
            if (auto* spawner = AzFramework::SpawnableEntitiesInterface::Get())
            {
                for (auto& piece : m_built)
                {
                    for (auto* list : { &piece.m_body, &piece.m_light })
                    {
                        for (auto& ticket : *list)
                        {
                            if (ticket.IsValid())
                            {
                                spawner->DespawnAllEntities(ticket);
                            }
                        }
                    }
                }
                for (auto* ticket : { &m_seamTicket, &m_crateTicket })
                {
                    if (ticket->IsValid())
                    {
                        spawner->DespawnAllEntities(*ticket);
                    }
                }
            }
            m_built.clear();
            m_seamTicket = AzFramework::EntitySpawnTicket();
            m_crateTicket = AzFramework::EntitySpawnTicket();
            m_seamEntities.clear();
            m_seamShown = -1.0f;
            m_crateUp = false;
            // The base stays in Base::State (and the save) while other levels play.
            Base::Get().m_requests.clear();
            Base::Get().m_active = false;
            for (auto& asset : m_buildAssets)
            {
                asset.Release();
            }
            for (auto& asset : m_kindAssets)
            {
                asset.Release();
            }
            m_seamAsset.Release();
            m_anchorAsset.Release();
            for (auto& exitAsset : m_exitAssets)
            {
                exitAsset.Release();
            }
            m_anchorLightAsset.Release();
            m_anchorTicket = AzFramework::EntitySpawnTicket();
            m_anchorLightTicket = AzFramework::EntitySpawnTicket();
            m_buildEnabled = false;
        }
        for (auto& asset : m_pickupAssets)
        {
            asset.Release();
        }
        for (auto& asset : m_clutterAssets)
        {
            asset.Release();
        }
        m_clutterAssets.clear();
        if (auto* registry = AZ::SettingsRegistry::Get())
        {
            registry->Set("/Hearth/Viewport/Stats", AZStd::string_view{});
        }
        for (auto& asset : m_pieceAssets)
        {
            asset.Release();
        }
    }

    bool EndlessLevelComponent::LoadPieceAssets()
    {
        const AZStd::string* paths[PieceCount] = { &m_wallPrefab, &m_pillarPrefab, &m_floorPrefab, &m_ceilingPrefab, &m_lightPrefab,
                                                   &m_lightFlickerPrefab, &m_lightDeadPrefab, &m_decalWetPrefab, &m_decalMoldPrefab,
                                                   &m_decalWornPrefab, &m_lightDyingPrefab, &m_propPrefab, &m_noclipPrefab,
                                                   &m_framePrefab, &m_screenPrefab };
        bool allFound = true;
        for (int i = 0; i < PieceCount; ++i)
        {
            if (paths[i]->empty())
            {
                continue; // optional piece (props) not used by this level
            }
            AZ::Data::AssetId id;
            AZ::Data::AssetCatalogRequestBus::BroadcastResult(id, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                paths[i]->c_str(), azrtti_typeid<AzFramework::Spawnable>(), false);
            if (!id.IsValid())
            {
                AZ_Error("NoclipProtocol", false, "Endless Level: tile piece '%s' not found. Has the prefab been created and processed?",
                    paths[i]->c_str());
                allFound = false;
                continue;
            }
            m_pieceAssets[i] = AZ::Data::AssetManager::Instance().GetAsset<AzFramework::Spawnable>(id, AZ::Data::AssetLoadBehavior::PreLoad);
        }
        LoadClutterAssets();
        return allFound;
    }

    void EndlessLevelComponent::LoadClutterAssets()
    {
        m_clutterAssets.clear();
        m_clutterAssets.resize(Clutter::KindCount);
        if (m_settings.m_style > 2)
        {
            return; // the intro facility has its own fixed set
        }
        int missing = 0;
        for (int k = 0; k < Clutter::KindCount; ++k)
        {
            // Level 9's houses bring their own furniture (SuburbHouses.h), whatever the level's style would have.
            bool home = false;
            for (int i = 0; m_settings.m_scene == 1 && i < Suburb::HouseCount && !home; ++i)
            {
                for (int f = 0; f < Suburb::Houses[i].m_furnitureCount && !home; ++f)
                {
                    home = Suburb::Houses[i].m_furniture[f].m_kind == k;
                }
            }
            // And the cars parked in its drives and at its kerbs.
            home = home || (m_settings.m_scene == 1 && AZStd::string_view(Clutter::Kinds[k].m_name).starts_with("Car"));
            if (Level0::KindWeight(m_settings, k, m_settings.m_style) <= 0 && !home)
            {
                continue; // never in this level
            }
            AZStd::string name = Clutter::Kinds[k].m_name;
            for (char& ch : name) { ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch))); }
            const AZStd::string assetPath = AZStd::string::format("prefabs/clutter/%s.spawnable", name.c_str());
            AZ::Data::AssetId id;
            AZ::Data::AssetCatalogRequestBus::BroadcastResult(id, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath, assetPath.c_str(),
                azrtti_typeid<AzFramework::Spawnable>(), false);
            if (!id.IsValid())
            {
                ++missing;
                continue;
            }
            m_clutterAssets[k] = AZ::Data::AssetManager::Instance().GetAsset<AzFramework::Spawnable>(id, AZ::Data::AssetLoadBehavior::PreLoad);
        }
        AZ_Warning("NoclipProtocol", missing == 0, "Endless Level: %d clutter props not found (run Tools/Clutter/make_clutter.py)", missing);
        int wanted = 0;
        for (const auto& asset : m_clutterAssets)
        {
            wanted += asset.GetId().IsValid() ? 1 : 0;
        }
        AZ_Printf("NoclipProtocol", "Clutter: %d kinds for this level (style %d, own recipe %s, clutter %.2f)", wanted, m_settings.m_style,
            m_settings.m_kindWeight ? "yes" : "no", m_settings.m_clutterChance);
    }

    bool EndlessLevelComponent::PieceAssetsReady() const
    {
        for (const auto& asset : m_exitAssets)
        {
            if (asset.GetId().IsValid() && !asset.IsReady() && !asset.IsError())
            {
                return false;
            }
        }
        for (const auto& asset : m_landmarkAssets)
        {
            if (asset.GetId().IsValid() && !asset.IsReady() && !asset.IsError())
            {
                return false;
            }
        }
        for (const auto& asset : m_pieceAssets)
        {
            if (asset.GetId().IsValid() && !asset.IsReady())
            {
                return false;
            }
        }
        for (const auto& asset : m_pickupAssets)
        {
            if (asset.GetId().IsValid() && !asset.IsReady())
            {
                return false;
            }
        }
        for (const auto& asset : m_clutterAssets)
        {
            if (asset.GetId().IsValid() && !asset.IsReady() && !asset.IsError())
            {
                return false;
            }
        }
        return true;
    }

    void EndlessLevelComponent::UpdateDeepWater([[maybe_unused]] float deltaTime)
    {
        // Level 37's pools are real and deep, so the ground's 20 km collider at z 0 has to go down out of their way
        // (every floor there is a walkable box). It goes down once the chunk under the player is in (so there's a floor
        // to stand on), and back up as soon as the level is another.
        // (Level 37's pools; Level 38's sea)
        const bool deep = (!m_outdoorLevel && m_settings.m_scene == 29) || m_settings.m_scene == 30 || m_settings.m_scene == 34 || m_settings.m_scene == 35 || m_settings.m_scene == 38 || m_settings.m_scene == 41; // and Level 41's tar, Level 42's and 45's abysses, Level 48's sea
        if (!m_groundCollider.IsValid())
        {
            AZ::ComponentApplicationBus::Broadcast(&AZ::ComponentApplicationRequests::EnumerateEntities, [&](AZ::Entity* entity)
            {
                if (entity->GetState() == AZ::Entity::State::Active && entity->GetName() == "GroundCollider") { m_groundCollider = entity->GetId(); }
            });
        }
        if (m_groundCollider.IsValid())
        {
            AZ::Entity* still = nullptr;
            AZ::ComponentApplicationBus::BroadcastResult(still, &AZ::ComponentApplicationRequests::FindEntity, m_groundCollider);
            if (!still) // the game level changed (indoors / outdoors): its own collider is new, at 0
            {
                m_groundCollider.SetInvalid();
                m_groundLowered = false;
                return;
            }
        }
        if (m_groundCollider.IsValid())
        {
            bool want = false;
            if (deep && m_followEntity.IsValid())
            {
                AZ::Vector3 me = AZ::Vector3::CreateZero();
                AZ::TransformBus::EventResult(me, m_followEntity, &AZ::TransformBus::Events::GetWorldTranslation);
                int cx = 0, cy = 0;
                Level0::WorldToChunk(m_settings, me.GetX(), me.GetY(), cx, cy);
                want = m_chunks.find(Key(cx, cy)) != m_chunks.end() || m_groundLowered;
            }
            if (want != m_groundLowered)
            {
                m_groundLowered = want;
                AZ::Vector3 at = AZ::Vector3::CreateZero();
                AZ::TransformBus::EventResult(at, m_groundCollider, &AZ::TransformBus::Events::GetWorldTranslation);
                // the collider's top sits at its translation's height plus half its depth; move it by the deepest pool
                const float drop = (m_settings.m_scene == 35 || m_settings.m_scene == 38) ? 300.0f : 11.0f; // Level 42: the abyss has no floor at all
                at.SetZ(at.GetZ() + (want ? -drop : drop));
                AZ::TransformBus::Event(m_groundCollider, &AZ::TransformBus::Events::SetWorldTranslation, at);
            }
        }
        // Level 41's tar is boiling: in it, it burns (wading a little, swimming more, under it fast). Level 44's acid
        // puddles burn too (only ever ankle-deep).
        if (m_settings.m_scene == 34 || m_settings.m_scene == 37)
        {
            if (auto* registry = AZ::SettingsRegistry::Get())
            {
                bool wading = false, swimming = false, under = false;
                registry->Get(wading, "/NoclipProtocol/Player/Wading");
                registry->Get(swimming, "/NoclipProtocol/Player/Swimming");
                registry->Get(under, "/NoclipProtocol/Player/Underwater");
                const double rate = under ? 30.0 : swimming ? 12.0 : wading ? 5.0 : 0.0;
                if (rate > 0.0)
                {
                    double damage = 0.0;
                    registry->Get(damage, "/NoclipProtocol/Player/Damage");
                    registry->Set("/NoclipProtocol/Player/Damage", damage + rate * static_cast<double>(deltaTime));
                }
            }
        }
        // Level 49's snipers: up out of the trenches, in no man's land, they find you within a couple of seconds and
        // keep hitting you every two and a half seconds until you get back down.
        if (m_settings.m_scene == 42 && m_followEntity.IsValid())
        {
            static float exposed = 0.0f;
            AZ::Vector3 me = AZ::Vector3::CreateZero();
            AZ::TransformBus::EventResult(me, m_followEntity, &AZ::TransformBus::Events::GetWorldTranslation);
            if (me.GetZ() > 1.5f)
            {
                const float before = exposed;
                exposed += deltaTime;
                if (exposed >= 2.0f && (before < 2.0f || std::floor((exposed - 2.0f) / 2.5f) != std::floor((before - 2.0f) / 2.5f)))
                {
                    if (auto* registry = AZ::SettingsRegistry::Get())
                    {
                        double damage = 0.0;
                        registry->Get(damage, "/NoclipProtocol/Player/Damage");
                        registry->Set("/NoclipProtocol/Player/Damage", damage + 22.0);
                    }
                }
            }
            else
            {
                exposed = 0.0f;
            }
        }
        // Under water the fog closes in, blue-green; back out, the level's own.
        bool under = false;
        if (auto* registry = AZ::SettingsRegistry::Get())
        {
            registry->Get(under, "/NoclipProtocol/Player/Underwater");
        }
        under = under && (deep || m_settings.m_scene == 36); // and Level 43's flooded Water World
        if (under != m_underwaterFog && m_outdoorSet)
        {
            m_underwaterFog = under;
            AZ::EntityId environment;
            AZ::ComponentApplicationBus::Broadcast(&AZ::ComponentApplicationRequests::EnumerateEntities, [&](AZ::Entity* entity)
            {
                if (entity->GetState() == AZ::Entity::State::Active && entity->GetName() == "Atom Default Environment") { environment = entity->GetId(); }
            });
            if (under) // keep the level's own fog to put back
            {
                AZ::Render::DeferredFogRequestsBus::EventResult(m_dryFogColor, environment, &AZ::Render::DeferredFogRequests::GetFogColor);
                AZ::Render::DeferredFogRequestsBus::EventResult(m_dryFogStart, environment, &AZ::Render::DeferredFogRequests::GetFogStartDistance);
                AZ::Render::DeferredFogRequestsBus::EventResult(m_dryFogEnd, environment, &AZ::Render::DeferredFogRequests::GetFogEndDistance);
            }
            const bool sea = m_settings.m_scene == 30 || m_settings.m_scene == 41; // the sea: murky, a few metres; the pools: clear blue-green; the tar: black at once
            const bool tar = m_settings.m_scene == 34 || m_settings.m_scene == 35; // and Level 42's black ocean
            const bool tank = m_settings.m_scene == 36; // Level 43's Water World: aquarium water, blue
            AZ::Render::DeferredFogRequestsBus::Event(environment, &AZ::Render::DeferredFogRequests::SetFogColor,
                under ? (tank ? AZ::Vector3(0.03f, 0.16f, 0.26f) : tar ? AZ::Vector3(0.0f, 0.0f, 0.0f) : sea ? AZ::Vector3(0.05f, 0.08f, 0.06f) : AZ::Vector3(0.05f, 0.3f, 0.28f)) : m_dryFogColor);
            AZ::Render::DeferredFogRequestsBus::Event(environment, &AZ::Render::DeferredFogRequests::SetFogStartDistance, under ? (tar ? 0.05f : 0.3f) : m_dryFogStart);
            AZ::Render::DeferredFogRequestsBus::Event(environment, &AZ::Render::DeferredFogRequests::SetFogEndDistance, under ? (tank ? 28.0f : tar ? 0.6f : sea ? 9.0f : 22.0f) : m_dryFogEnd);
        }
    }

    void EndlessLevelComponent::OnTick([[maybe_unused]] float deltaTime, [[maybe_unused]] AZ::ScriptTimePoint time)
    {
        UpdateHums(deltaTime);
        if (m_outdoorLevel && !m_outdoorSet)
        {
            SetUpOutdoors(deltaTime);
        }
        else if (!m_outdoorLevel && !m_outdoorSet && (m_settings.m_scene == 26 || m_settings.m_scene == 27 || m_settings.m_scene == 29 || m_settings.m_scene == 33))
        {
            // Level 34's sewer has no light of its own: the Backrooms' warm fog would glow down the long tunnels, so
            // its fog is black and closer.
            m_outdoorTries += deltaTime;
            AZ::EntityId environment;
            AZ::ComponentApplicationBus::Broadcast(&AZ::ComponentApplicationRequests::EnumerateEntities, [&](AZ::Entity* entity)
            {
                if (entity->GetState() == AZ::Entity::State::Active && entity->GetName() == "Atom Default Environment") { environment = entity->GetId(); }
            });
            if (environment.IsValid() || m_outdoorTries > 5.0f)
            {
                m_outdoorSet = true;
                AZ::Render::DeferredFogRequestsBus::Event(environment, &AZ::Render::DeferredFogRequests::SetFogColor,
                    m_settings.m_scene == 29 ? AZ::Vector3(0.3f, 0.34f, 0.34f) : (m_settings.m_scene == 33 ? AZ::Vector3(0.01f, 0.012f, 0.04f) : AZ::Vector3(0.0f, 0.0f, 0.0f))); // the Poolrooms: pale; the arcade: deep blue dark
                AZ::Render::DeferredFogRequestsBus::Event(environment, &AZ::Render::DeferredFogRequests::SetFogStartDistance, m_settings.m_scene == 27 ? 20.0f : (m_settings.m_scene == 29 ? 18.0f : (m_settings.m_scene == 33 ? 22.0f : 6.0f)));
                AZ::Render::DeferredFogRequestsBus::Event(environment, &AZ::Render::DeferredFogRequests::SetFogEndDistance, m_settings.m_scene == 27 ? 70.0f : (m_settings.m_scene == 29 ? 60.0f : (m_settings.m_scene == 33 ? 85.0f : 26.0f)));
            }
        }
        UpdateDeepWater(deltaTime);
        UpdateWaterFx(deltaTime);
        UpdateSkyDisc();
        CheckNoclipSpots();
        CheckExits();
        UpdateHabitableZone(deltaTime);
        UpdateThreshold(deltaTime);
        UpdateUtilityHalls(deltaTime);
        if (s_exitGo != -2 && m_followEntity.IsValid())
        {
            const int want = s_exitGo;
            s_exitGo = -2;
            AZ::Vector3 me = AZ::Vector3::CreateZero();
            AZ::TransformBus::EventResult(me, m_followEntity, &AZ::TransformBus::Events::GetWorldTranslation);
            const Level0::ChunkLayout::Exit* best = nullptr;
            float bestD = 1.0e9f;
            for (const auto& [key, chunk] : m_chunks)
            {
                for (const Level0::ChunkLayout::Exit& exit : chunk.m_exits)
                {
                    const float d = std::hypot(exit.m_at.m_x - me.GetX(), exit.m_at.m_y - me.GetY());
                    if ((want < 0 || exit.m_kind == want) && d < bestD)
                    {
                        bestD = d;
                        best = &exit;
                    }
                }
            }
            AZ::Entity* entity = nullptr;
            AZ::ComponentApplicationBus::BroadcastResult(entity, &AZ::ComponentApplicationRequests::FindEntity, m_followEntity);
            auto* player = entity ? entity->FindComponent<FirstPersonControllerComponent>() : nullptr;
            if (best && player)
            {
                // The way it faces (door) / the stairs' top end: R(yaw) * +Y.
                const float fx = -std::sin(best->m_yaw), fy = std::cos(best->m_yaw);
                const float reach = best->m_kind == 0 ? 3.0f : (best->m_kind == 1 ? (best->m_yaw != 0.0f ? best->m_halfX : best->m_halfY) + 2.2f : 3.2f);
                const AZ::Vector3 stand(best->m_at.m_x + fx * reach, best->m_at.m_y + fy * reach, me.GetZ());
                const float yaw = std::atan2(fx, -fy); // looking back at it
                player->Teleport(stand, yaw, AZ::DegToRad(best->m_kind == 0 ? 0.0f : -25.0f), true, true);
                AZ_Printf("NoclipProtocol", "exit_go: %s at %.1f %.1f (%.0f m away)", best->m_kind == 0 ? "door" : best->m_kind == 1 ? "stairs" : "water",
                          best->m_at.m_x, best->m_at.m_y, bestD);
            }
            else
            {
                AZ_Printf("NoclipProtocol", "exit_go: none loaded nearby");
            }
        }
        PublishPlayerState();
        // First frame (every entity is active by now): turn the player toward the most open view,
        // so a run never starts staring at a wall.
        if (!m_facedPlayer && m_followEntity.IsValid())
        {
            m_facedPlayer = true;
            AZ::Vector3 start = AZ::Vector3::CreateZero();
            AZ::TransformBus::EventResult(start, m_followEntity, &AZ::TransformBus::Events::GetWorldTranslation);
            AZStd::string arrived;
            if (auto* registry = AZ::SettingsRegistry::Get())
            {
                registry->Get(arrived, "/NoclipProtocol/Level/Arrived");
                registry->Set("/NoclipProtocol/Level/Arrived", AZStd::string());
            }
            FirstPersonControllerComponent* player = nullptr;
            AZ::Entity* entity = nullptr;
            AZ::ComponentApplicationBus::BroadcastResult(entity, &AZ::ComponentApplicationRequests::FindEntity, m_followEntity);
            if (entity)
            {
                player = entity->FindComponent<FirstPersonControllerComponent>();
            }
            if (m_settings.m_style == 0 && m_settings.m_catalog < 0 && arrived == "breach" && player)
            {
                // Stepped out of Breach 4-A: in front of the hole in the spawn room's south wall, facing into the room.
                player->Teleport(AZ::Vector3(Level0::Level0Breach::ArriveX, Level0::Level0Breach::ArriveY, start.GetZ()), 0.0f, 0.0f, true, true);
            }
            else if (m_mainMenu && player)
            {
                // The main menu's backdrop: inside Level 0's spawn room, looking at Breach 4-A in its south wall.
                player->Teleport(AZ::Vector3(Level0::Level0Breach::X + 1.2f, Level0::Level0Breach::Y + 6.5f, start.GetZ()),
                    AZ::DegToRad(172.0f), AZ::DegToRad(2.0f), true, true);
            }
            else if (m_settings.m_style == 3 && player)
            {
                // The intro always starts at the lift end of the corridor, looking down it.
                const Level0::Point spawn = Level0::SpawnPoint(m_settings);
                player->Teleport(AZ::Vector3(spawn.m_x, spawn.m_y, start.GetZ()), 0.0f, 0.0f, true, true);
            }
            else
            {
                const float yaw = Level0::OpenestYaw(m_settings, start.GetX(), start.GetY());
                AZ::TransformBus::Event(m_followEntity, &AZ::TransformBus::Events::SetWorldRotationQuaternion,
                    AZ::Quaternion::CreateRotationZ(yaw));
            }
        }

        if (m_assetsMissing || !PieceAssetsReady())
        {
            return;
        }
        if (!m_announced)
        {
            m_announced = true;
            AZ_Printf("NoclipProtocol", "Endless Level 0: tile pieces loaded, generating around the player");
        }
        DoBuildRequests();

        AZ::Vector3 position = AZ::Vector3::CreateZero();
        if (m_followEntity.IsValid())
        {
            AZ::TransformBus::EventResult(position, m_followEntity, &AZ::TransformBus::Events::GetWorldTranslation);
        }
        int playerX = 0;
        int playerY = 0;
        Level0::WorldToChunk(m_settings, position.GetX(), position.GetY(), playerX, playerY);
        if (!m_mainMenu && m_settings.m_style <= 2)
        {
            UpdateBase(deltaTime, position);
        }
        // The reality anchor: against the spawn room's west wall, facing into the room, with its glow.
        if (m_anchorAsset.IsReady() && !m_anchorTicket.IsValid())
        {
            const float cell = m_settings.m_cellSize;
            const float x = -static_cast<float>(m_settings.m_spawnRoomRadius) * cell + 1.3f, y = cell * 0.5f;
            m_anchorTicket = AzFramework::EntitySpawnTicket(m_anchorAsset);
            SpawnBox(m_anchorTicket, Level0::Box{ x, y, 0.0f, 1.0f, 1.0f, 1.0f }, false, AZ::DegToRad(-90.0f));
            if (m_anchorLightAsset.IsReady())
            {
                m_anchorLightTicket = AzFramework::EntitySpawnTicket(m_anchorLightAsset);
                SpawnBox(m_anchorLightTicket, Level0::Box{ x, y, 1.85f, 1.0f, 1.0f, 1.0f }, false, 0.0f);
            }
            if (auto* registry = AZ::SettingsRegistry::Get())
            {
                registry->Set("/NoclipProtocol/Base/AnchorX", static_cast<double>(x));
                registry->Set("/NoclipProtocol/Base/AnchorY", static_cast<double>(y));
            }
            AZ_Printf("NoclipProtocol", "Reality anchor up at %.1f %.1f: the spawn room is shielded", x, y);
        }

        // For the debug overlay: the seed and the chunk the player is in (0, 0 is the forward base).
        if (auto* registry = AZ::SettingsRegistry::Get())
        {
            registry->Set("/NoclipProtocol/Level0/Seed", AZStd::string::format("%llu", static_cast<unsigned long long>(m_settings.m_seed)));
            registry->Set("/NoclipProtocol/Level0/PlayerChunk", AZStd::string::format("%d, %d%s", playerX, playerY,
                (playerX == 0 && playerY == 0) ? " · forward base" : ""));
        }

        // Shift the rooms (a Hearth Blocks script asked): every chunk but the player's is rebuilt with new rooms.
        if (auto* registry = AZ::SettingsRegistry::Get())
        {
            AZ::s64 shifts = 0;
            registry->Get(shifts, "/NoclipProtocol/Level0/Shifts");
            if (shifts != m_shiftsSeen)
            {
                m_shiftsSeen = shifts;
                m_settings.m_seed += 0x9E3779B97F4A7C15ull;
                for (auto it = m_chunks.begin(); it != m_chunks.end();)
                {
                    if (it->second.m_x == playerX && it->second.m_y == playerY)
                    {
                        ++it;
                        continue;
                    }
                    DespawnChunk(it->second);
                    it = m_chunks.erase(it);
                }
                AZ_Printf("NoclipProtocol", "Endless Level 0: the rooms shifted");
            }
        }

        UpdateShifting(deltaTime, position, playerX, playerY);

        // Testing switch: clutter off/on (noclip_clutter); every loaded chunk is rebuilt.
        if (auto* registry = AZ::SettingsRegistry::Get())
        {
            bool off = false;
            registry->Get(off, "/NoclipProtocol/Level0/ClutterOff");
            if (off != m_clutterOff)
            {
                m_clutterOff = off;
                Level0::Settings styled; // the level's own clutter amounts, from a fresh copy of its style
                styled.m_style = m_settings.m_style;
                Level0::ApplyStyle(styled);
                m_settings.m_clutterChance = off ? 0.0f : styled.m_clutterChance;
                m_settings.m_scatterChance = off ? 0.0f : styled.m_scatterChance;
                for (auto& entry : m_chunks)
                {
                    DespawnChunk(entry.second);
                }
                m_chunks.clear();
            }
        }

        // Unload chunks that are far away.
        for (auto it = m_chunks.begin(); it != m_chunks.end();)
        {
            const int distance = AZStd::max(abs(it->second.m_x - playerX), abs(it->second.m_y - playerY));
            if (distance > m_unloadRadius)
            {
                DespawnChunk(it->second);
                it = m_chunks.erase(it);
            }
            else
            {
                ++it;
            }
        }

        // Build missing chunks, nearest first, a few per frame so there's no hitch.
        int built = 0;
        for (int ring = 0; ring <= m_loadRadius && built < m_chunksPerFrame; ++ring)
        {
            for (int dx = -ring; dx <= ring && built < m_chunksPerFrame; ++dx)
            {
                for (int dy = -ring; dy <= ring && built < m_chunksPerFrame; ++dy)
                {
                    if (AZStd::max(abs(dx), abs(dy)) != ring)
                    {
                        continue; // only this ring's edge
                    }
                    const int cx = playerX + dx;
                    const int cy = playerY + dy;
                    if (m_chunks.find(Key(cx, cy)) == m_chunks.end())
                    {
                        SpawnChunk(cx, cy);
                        ++built;
                    }
                }
            }
        }

        PublishStats();
        DrawChunkBorders();
    }

    // Hearth Engine viewport (approved mockup "Editor"): "9 chunks · 412 pieces" in the status line, and the
    // Chunks button there turns on chunk borders. Both go through the settings registry so the engine needs no game code.
    void EndlessLevelComponent::PublishStats()
    {
        int pieces = 0;
        for (const auto& entry : m_chunks)
        {
            pieces += entry.second.m_pieces;
        }
        const AZStd::string text = AZStd::string::format("%d chunks · %d pieces", static_cast<int>(m_chunks.size()), pieces);
        if (text != m_statsShown)
        {
            m_statsShown = text;
            if (auto* registry = AZ::SettingsRegistry::Get())
            {
                registry->Set("/Hearth/Viewport/Stats", text);
            }
        }
    }

    void EndlessLevelComponent::DrawChunkBorders() const
    {
        bool show = false;
        if (auto* registry = AZ::SettingsRegistry::Get())
        {
            registry->Get(show, "/Hearth/Viewport/ShowChunks");
        }
        if (!show)
        {
            return;
        }
        AzFramework::DebugDisplayRequestBus::BusPtr debugBus;
        AzFramework::DebugDisplayRequestBus::Bind(debugBus, AzFramework::g_defaultSceneEntityDebugDisplayId);
        AzFramework::DebugDisplayRequests* debug = AzFramework::DebugDisplayRequestBus::FindFirstHandler(debugBus);
        if (!debug)
        {
            return;
        }
        const float size = m_settings.m_cellSize * static_cast<float>(m_settings.m_chunkCells);
        const float top = m_settings.m_ceilingHeight;
        debug->SetColor(AZ::Color(0.91f, 0.45f, 0.23f, 1.0f)); // ember
        for (const auto& entry : m_chunks)
        {
            const float x0 = static_cast<float>(entry.second.m_x) * size;
            const float y0 = static_cast<float>(entry.second.m_y) * size;
            const AZ::Vector3 corners[4] = { AZ::Vector3(x0, y0, 0.05f), AZ::Vector3(x0 + size, y0, 0.05f),
                                             AZ::Vector3(x0 + size, y0 + size, 0.05f), AZ::Vector3(x0, y0 + size, 0.05f) };
            for (int i = 0; i < 4; ++i)
            {
                debug->DrawLine(corners[i], corners[(i + 1) % 4]);
                debug->DrawLine(corners[i], corners[i] + AZ::Vector3(0.0f, 0.0f, top));
            }
        }
    }

    bool EndlessLevelComponent::ChunkInView(int chunkX, int chunkY, const AZ::Vector3& eye, const AZ::Vector3& forward) const
    {
        // Conservative: walls don't hide anything here. A chunk counts as seen if any point of it lies within a wide
        // cone (70 degrees either side, wider than the screen), or the player is close enough to glimpse it sideways.
        const float size = m_settings.m_cellSize * static_cast<float>(m_settings.m_chunkCells);
        const float x0 = static_cast<float>(chunkX) * size;
        const float y0 = static_cast<float>(chunkY) * size;
        const float nearX = AZStd::clamp(eye.GetX(), x0, x0 + size);
        const float nearY = AZStd::clamp(eye.GetY(), y0, y0 + size);
        const float dx0 = nearX - eye.GetX();
        const float dy0 = nearY - eye.GetY();
        if (dx0 * dx0 + dy0 * dy0 < 3.0f * 3.0f)
        {
            return true;
        }
        constexpr int steps = 8;
        const float cosHalf = 0.342f; // cos 70 degrees
        for (int i = 0; i <= steps; ++i)
        {
            for (int j = 0; j <= steps; ++j)
            {
                const float dx = x0 + size * static_cast<float>(i) / steps - eye.GetX();
                const float dy = y0 + size * static_cast<float>(j) / steps - eye.GetY();
                const float length = std::sqrt(dx * dx + dy * dy);
                if (length < 0.01f || (dx * forward.GetX() + dy * forward.GetY()) / length > cosHalf)
                {
                    return true;
                }
            }
        }
        return false;
    }

    void EndlessLevelComponent::UpdateShifting(float deltaTime, const AZ::Vector3& eye, int playerX, int playerY)
    {
        if (m_settings.m_style > 2 || m_mainMenu || !m_followEntity.IsValid())
        {
            return;
        }
        auto* registry = AZ::SettingsRegistry::Get();
        if (!registry)
        {
            return;
        }
        double sanity = 1.0;
        registry->Get(sanity, "/NoclipProtocol/Hud/player.sanity");
        bool forced = false;
        registry->Get(forced, "/NoclipProtocol/Level0/ForceShift");
        if (forced)
        {
            registry->Set("/NoclipProtocol/Level0/ForceShift", false);
        }
        // Below half sanity the rooms start to move: every 18 s at first, every 3 s when almost gone.
        constexpr double startsBelow = 0.5;
        if (!forced)
        {
            if (sanity >= startsBelow)
            {
                m_shiftClock = 0.0f;
                return;
            }
            const float t = AZStd::clamp(static_cast<float>((startsBelow - sanity) / 0.45), 0.0f, 1.0f);
            const float interval = 18.0f + (3.0f - 18.0f) * t;
            m_shiftClock += deltaTime;
            if (m_shiftClock < interval)
            {
                return;
            }
            m_shiftClock = 0.0f;
        }

        AZ::Quaternion rotation = AZ::Quaternion::CreateIdentity();
        AZ::TransformBus::EventResult(rotation, m_followEntity, &AZ::TransformBus::Events::GetWorldRotationQuaternion);
        AZ::Vector3 forward = rotation.TransformVector(AZ::Vector3::CreateAxisY());
        forward.SetZ(0.0f);
        forward = forward.GetLengthSq() > 1.0e-4f ? forward.GetNormalized() : AZ::Vector3::CreateAxisY();

        // Out-of-sight chunks near enough to be rebuilt straight away (the load loop puts them back next frame).
        AZStd::vector<AZ::u64> hidden;
        for (const auto& [key, chunk] : m_chunks)
        {
            const int distance = AZStd::max(abs(chunk.m_x - playerX), abs(chunk.m_y - playerY));
            if (distance == 0 || distance > m_loadRadius || ChunkInView(chunk.m_x, chunk.m_y, eye, forward))
            {
                continue;
            }
            // The forward base's room never rearranges itself (its chunks hold the base, its floor holds the pieces).
            if (m_buildEnabled)
            {
                const Base::State& base = Base::Get();
                const float size = m_settings.m_cellSize * static_cast<float>(m_settings.m_chunkCells);
                const float x0 = chunk.m_x * size, y0 = chunk.m_y * size;
                if (x0 < base.m_maxX && x0 + size > base.m_minX && y0 < base.m_maxY && y0 + size > base.m_minY)
                {
                    continue;
                }
            }
            hidden.push_back(key);
        }
        if (hidden.empty())
        {
            return;
        }
        // One at a time (all of them when forced from the console), so the change creeps rather than jumps.
        const size_t first = forced ? 0 : static_cast<size_t>(m_shiftsDone * 2654435761u) % hidden.size();
        const size_t count = forced ? hidden.size() : 1;
        for (size_t i = 0; i < count; ++i)
        {
            const AZ::u64 key = hidden[(first + i) % hidden.size()];
            auto it = m_chunks.find(key);
            if (it == m_chunks.end())
            {
                continue;
            }
            ++m_chunkShifts[key];
            ++m_shiftsDone;
            AZ_Printf("NoclipProtocol", "Endless Level: chunk %d, %d shifted (%d) at sanity %.0f%%", it->second.m_x, it->second.m_y,
                m_chunkShifts[key], sanity * 100.0);
            DespawnChunk(it->second);
            m_chunks.erase(it);
        }
        registry->Set("/NoclipProtocol/Level0/ShiftsDone", static_cast<AZ::s64>(m_shiftsDone));
    }

    void EndlessLevelComponent::SpawnChunk(int chunkX, int chunkY)
    {
        const auto shifted = m_chunkShifts.find(Key(chunkX, chunkY));
        const int shift = shifted == m_chunkShifts.end() ? 0 : shifted->second;
        const Level0::ChunkLayout layout = Level0::GenerateChunk(m_settings, chunkX, chunkY, shift);

        Chunk chunk;
        chunk.m_x = chunkX;
        chunk.m_y = chunkY;
        chunk.m_shift = shift;
        chunk.m_tickets.reserve(PieceCount);
        const int piecesBefore = m_spawnedPieces;
        for (int i = 0; i < PieceCount; ++i)
        {
            if (m_pieceAssets[i].GetId().IsValid())
            {
                chunk.m_tickets.emplace_back(m_pieceAssets[i]);
            }
            else
            {
                chunk.m_tickets.emplace_back(); // unused piece: an empty ticket that never spawns
            }
        }

        for (const Level0::Box& wall : layout.m_walls)
        {
            SpawnBox(chunk.m_tickets[PieceWall], wall, true, 0.0f, false, 0);
        }
        // Outdoors the pillars are landmarks: trees, houses and street lamps (Tripo3D models), not boxes.
        // The trees, houses and lamps must all be there; the grass is spawned only where its prefab is (else bare lawn).
        bool landmarks = IsOutdoors() || m_settings.m_scene == 11 || m_settings.m_scene == 15 || m_settings.m_scene == 19 || m_settings.m_scene == 27 || m_settings.m_scene == 28 || m_settings.m_scene == 30 || m_settings.m_scene == 33 || m_settings.m_scene == 37 || HabitableZone(); // and the indoor scenes' models (Level 1's crates, pipes, bulbs)
        for (int i = 0; i < 5; ++i)
        {
            landmarks = landmarks && m_landmarkAssets[i].IsReady();
        }
        const size_t landmarkTickets = chunk.m_tickets.size();
        int ticketOf[LandmarkCount];
        for (int& t : ticketOf) { t = -1; }
        if (landmarks)
        {
            for (int i = 0; i < LandmarkCount; ++i)
            {
                if (m_landmarkAssets[i].IsReady())
                {
                    ticketOf[i] = static_cast<int>(chunk.m_tickets.size() - landmarkTickets);
                    chunk.m_tickets.emplace_back(m_landmarkAssets[i]);
                }
            }
        }
        if (m_enablePillars)
        {
            for (const Level0::Box& pillar : layout.m_pillars)
            {
                // outdoors a pillar becomes a tree or a shed; not where the level's pillars are columns or rails (the
                // spring cavern's rock, the car park's columns, the airport, Level 38's roof rails)
                const int scene = m_settings.m_scene;
                if (landmarks && scene != 19 && scene != 27 && scene != 28 && scene != 30 && scene != 33 && scene != 34 && scene != 35 && scene != 36 && scene != 37 && scene != 38 && scene != 39 && scene != 40 && scene != 41 && scene != 42 && scene != 43 && !HabitableZone() && !layout.m_roofed)
                {
                    const AZ::u64 h = m_settings.m_seed ^ (static_cast<AZ::u64>(static_cast<AZ::s64>(pillar.m_cx)) * 0x9E3779B97F4A7C15ull)
                                    ^ (static_cast<AZ::u64>(static_cast<AZ::s64>(pillar.m_cy)) * 0xC2B2AE3D27D4EB4Full);
                    const int roll = static_cast<int>((h ^ (h >> 31)) % 100ull);
                    const int pick = roll < m_landmarkShare[0] ? 0 : (roll < m_landmarkShare[0] + m_landmarkShare[1] ? 1 : 2);
                    const float yaw = static_cast<float>((h >> 13) % 628ull) / 100.0f;
                    SpawnBox(chunk.m_tickets[landmarkTickets + pick], Level0::Box{ pillar.m_cx, pillar.m_cy, 0.0f, 1.0f, 1.0f, 1.0f }, false, yaw);
                    continue;
                }
                SpawnBox(chunk.m_tickets[PiecePillar], pillar, true, 0.0f, false, 0);
            }
        }
        // Outdoor scenes: the street surface, raised sidewalks, and the houses, trees and lamps standing on them.
        for (const Level0::Box& road : layout.m_roads)
        {
            SpawnBox(chunk.m_tickets[PieceFloor], road, true, 0.0f, false, 4);
        }
        for (const Level0::Box& walk : layout.m_sidewalks)
        {
            SpawnBox(chunk.m_tickets[PieceFloor], walk, true, 0.0f, false, 5);
        }
        for (const Level0::Box& pool : layout.m_pools)
        {
            SpawnBox(chunk.m_tickets[PieceFloor], pool, true, 0.0f, false, 6);
        }
        for (const Level0::Box& light : layout.m_caustics)
        {
            SpawnBox(chunk.m_tickets[PieceFloor], light, true, 0.0f, false, 7);
        }
        if (landmarks)
        {
            for (const Level0::ChunkLayout::Placed& placed : layout.m_placed)
            {
                const int kind = AZStd::clamp(placed.m_kind, 0, LandmarkCount - 1);
                if (ticketOf[kind] < 0)
                {
                    continue;
                }
                SpawnBox(chunk.m_tickets[landmarkTickets + ticketOf[kind]], Level0::Box{ placed.m_at.m_x, placed.m_at.m_y,
                    (m_settings.m_scene == 27 || m_settings.m_scene == 42 || HabitableZone()) ? placed.m_at.m_z : 0.0f, 1.0f, 1.0f, 1.0f }, false, placed.m_yaw); // the car park's upper floors
                if (kind == 3 || kind == 4)
                {
                    chunk.m_litLights.push_back(AZ::Vector3(placed.m_at.m_x, placed.m_at.m_y, kind == 4 ? -1.0f : 1.0f));
                }
            }
        }
        // Level 9's houses: one ticket per kind of house, each placed whole and turned to face its street.
        {
            int houseTicket[Suburb::HouseCount];
            for (int i = 0; i < Suburb::HouseCount; ++i)
            {
                houseTicket[i] = -1;
            }
            for (const Level0::ChunkLayout::HousePlaced& house : layout.m_houses)
            {
                const int v = AZStd::clamp(house.m_variant, 0, Suburb::HouseCount - 1);
                if (!m_houseAssets[v].IsReady())
                {
                    continue;
                }
                if (houseTicket[v] < 0)
                {
                    houseTicket[v] = static_cast<int>(chunk.m_tickets.size());
                    chunk.m_tickets.emplace_back(m_houseAssets[v]);
                }
                SpawnBox(chunk.m_tickets[houseTicket[v]], Level0::Box{ house.m_at.m_x, house.m_at.m_y, 0.0f, 1.0f, 1.0f, 1.0f }, false, house.m_yaw);
            }
        }
        // Level 9's props: one ticket per kind; wires stretched between their poles.
        if (!layout.m_suburbProps.empty() && static_cast<int>(m_suburbPropAssets.size()) == Suburb::PropCount)
        {
            AZStd::vector<int> propTicket(Suburb::PropCount, -1);
            for (const Level0::ChunkLayout::PropPlaced& prop : layout.m_suburbProps)
            {
                const int k = prop.m_kind;
                if (k < 0 || k >= Suburb::PropCount || !m_suburbPropAssets[k].IsReady())
                {
                    continue;
                }
                if (propTicket[k] < 0)
                {
                    propTicket[k] = static_cast<int>(chunk.m_tickets.size());
                    chunk.m_tickets.emplace_back(m_suburbPropAssets[k]);
                }
                const bool stretch = prop.m_size.m_x != 1.0f || prop.m_size.m_y != 1.0f || prop.m_size.m_z != 1.0f;
                SpawnBox(chunk.m_tickets[propTicket[k]], Level0::Box{ prop.m_at.m_x, prop.m_at.m_y, prop.m_at.m_z, prop.m_size.m_x,
                    prop.m_size.m_y, prop.m_size.m_z }, stretch, prop.m_yaw);
            }
        }
        if (layout.m_hasSlabs)
        {
            // A hole only when its stairs or pool can go in it (their prefabs loaded), else the floor whole.
            bool holesReady = true;
            for (const Level0::ChunkLayout::Exit& exit : layout.m_exits)
            {
                holesReady = holesReady && (exit.m_kind == 0 || exit.m_kind >= 3 || m_exitAssets[AZStd::clamp(exit.m_kind, 0, 2)].IsReady());
            }
            if (layout.m_floorParts.empty() || !holesReady)
            {
                SpawnBox(chunk.m_tickets[PieceFloor], layout.m_floor, true, 0.0f, false, m_settings.m_scene == 1 ? 6 : 1);
            }
            for (const Level0::Box& part : holesReady ? layout.m_floorParts : std::vector<Level0::Box>())
            {
                SpawnBox(chunk.m_tickets[PieceFloor], part, true, 0.0f, false, 1); // round a hole (stairs, water)
            }
            if (!IsOutdoors() || layout.m_roofed) // outdoors: the sky (but not over Level 38's folded rooms)
            {
                SpawnBox(chunk.m_tickets[PieceCeiling], layout.m_ceiling, true, 0.0f, false, 2);
            }
        }
        for (const Level0::Light& light : IsOutdoors() && !layout.m_roofed && !layout.m_lit ? AZStd::vector<Level0::Light>() : AZStd::vector<Level0::Light>(layout.m_lights.begin(), layout.m_lights.end()))
        {
            Level0::LightState state = light.m_state;
            if (state == Level0::LightState::Flickering && !m_enableFlicker)
            {
                state = Level0::LightState::Working;
            }
            if (state == Level0::LightState::Dying && !m_enableDyingLights)
            {
                state = Level0::LightState::Working;
            }
            if (state == Level0::LightState::Dead && !m_enableDeadLights)
            {
                continue;
            }
            Piece piece = PieceLightDead;
            if (state == Level0::LightState::Working)
            {
                piece = m_enableLightBulbs ? PieceLight : PieceLightDead; // no bulbs: show a panel, no light
            }
            else if (state == Level0::LightState::Flickering)
            {
                piece = PieceLightFlicker;
            }
            else if (state == Level0::LightState::Dying)
            {
                piece = m_enableLightBulbs ? PieceLightDying : PieceLightDead;
            }
            if (piece == PieceLight || piece == PieceLightDying || piece == PieceLightFlicker)
            {
                chunk.m_litLights.push_back(AZ::Vector3(light.m_position.m_x, light.m_position.m_y,
                    piece == PieceLightFlicker ? -1.0f : 1.0f)); // z: -1 marks a flickering one (half as much light)
            }
            SpawnBox(chunk.m_tickets[piece],
                Level0::Box{ light.m_position.m_x, light.m_position.m_y, light.m_position.m_z, 1.0f, 1.0f, 1.0f }, false, 0.0f,
                piece == PieceLight || piece == PieceLightDying, 3);
        }
        if (m_enableStains)
        {
            for (const Level0::Decal& decal : layout.m_decals)
            {
                const Piece piece = decal.m_type == Level0::DecalType::Wet ? PieceDecalWet
                                  : (decal.m_type == Level0::DecalType::Mold ? PieceDecalMold : PieceDecalWorn);
                // Stains are paper-thin see-through patches lying on the carpet (a few mm up, so they never z-fight).
                SpawnBox(chunk.m_tickets[piece],
                    Level0::Box{ decal.m_position.m_x, decal.m_position.m_y, 0.01f, decal.m_size, decal.m_size, 0.01f }, true, decal.m_yawRadians);
            }
        }

        // Clutter: authored at real size, so placed and turned, never stretched.
        if (!layout.m_clutter.empty() && static_cast<int>(m_clutterAssets.size()) == Clutter::KindCount)
        {
            chunk.m_clutter.resize(Clutter::KindCount);
            for (const auto& item : layout.m_clutter)
            {
                const int k = item.m_kind;
                if (k < 0 || k >= Clutter::KindCount || !m_clutterAssets[k].IsReady())
                {
                    continue;
                }
                if (!chunk.m_clutter[k].IsValid())
                {
                    chunk.m_clutter[k] = AzFramework::EntitySpawnTicket(m_clutterAssets[k]);
                }
                SpawnBox(chunk.m_clutter[k], Level0::Box{ item.m_at.m_x, item.m_at.m_y, item.m_at.m_z, 1.0f, 1.0f, 1.0f }, false, item.m_yaw);
            }
        }

        if (chunk.m_tickets[PieceProp].IsValid())
        {
            for (const Level0::Box& prop : layout.m_props)
            {
                SpawnBox(chunk.m_tickets[PieceProp], prop, true);
            }
        }

        // The ways on (Level0Layout step 12): a door, stairs down, a drop into water.
        for (const Level0::ChunkLayout::Exit& exit : layout.m_exits)
        {
            if (exit.m_kind >= 3) // no model of their own (7, 8: Level 0's flickering wall and holes are its voids)
            {
                chunk.m_exits.push_back(exit); // a fall into the void, a drain at a pool's bottom, a revolving door (its model is a landmark): nothing to draw
                continue;
            }
            const auto& asset = m_exitAssets[AZStd::clamp(exit.m_kind, 0, 2)];
            if (asset.IsReady())
            {
                chunk.m_exits.push_back(exit);
                chunk.m_exitTickets.emplace_back(asset);
                SpawnBox(chunk.m_exitTickets.back(), Level0::Box{ exit.m_at.m_x, exit.m_at.m_y, 0.0f, 1.0f, 1.0f, 1.0f }, false, exit.m_yaw);
            }
        }
        for (const Level0::Point& spot : layout.m_noclipSpots)
        {
            chunk.m_noclipSpots.push_back(AZ::Vector3(spot.m_x, spot.m_y, spot.m_z));
            if (chunk.m_tickets[PieceNoclip].IsValid())
            {
                if (m_settings.m_style == 3)
                {
                    // Breach 4-A: a 3 m wide hole hanging in its frame, facing down the corridor.
                    SpawnBox(chunk.m_tickets[PieceNoclip], Level0::Box{ spot.m_x, spot.m_y, 1.35f, 3.0f, 0.1f, 2.7f }, true);
                }
                else
                {
                    // A tall, thin tear standing in the middle of the cell.
                    SpawnBox(chunk.m_tickets[PieceNoclip], Level0::Box{ spot.m_x, spot.m_y, 1.15f, 0.9f, 0.06f, 2.3f }, true,
                        static_cast<float>(chunk.m_x * 7 + chunk.m_y * 3));
                }
            }
        }
        if (chunk.m_tickets[PieceNoclip].IsValid())
        {
            for (const Level0::Box& hole : layout.m_voids)
            {
                SpawnBox(chunk.m_tickets[PieceNoclip], hole, true);
            }
        }
        // Supplies: each its own spawn, so picking one up removes just that one.
        for (const auto& pickup : layout.m_pickups)
        {
            const AZ::u64 id = Key(chunkX, chunkY) ^ (static_cast<AZ::u64>(pickup.m_index + 1) << 48);
            const int kind = AZStd::clamp(pickup.m_kind, 0, 5);
            if (m_collected.find(id) != m_collected.end() || !m_pickupAssets[kind].IsReady())
            {
                continue;
            }
            // Scrap: a bent plate; wire: a coil; fuel: a jerry can; Almond Water: a bottle; a Foundation document folder; a sample jar.
            static const float sizes[6][3] = { { 0.5f, 0.34f, 0.12f }, { 0.3f, 0.3f, 0.16f }, { 0.36f, 0.18f, 0.46f }, { 0.09f, 0.09f, 0.28f },
                                               { 0.32f, 0.24f, 0.03f }, { 0.1f, 0.1f, 0.16f } };
            Chunk::LivePickup live{ AZ::Vector3(pickup.m_at.m_x, pickup.m_at.m_y, 0.0f), kind, pickup.m_index,
                                    AzFramework::EntitySpawnTicket(m_pickupAssets[kind]) };
            SpawnBox(live.m_ticket, Level0::Box{ pickup.m_at.m_x, pickup.m_at.m_y, sizes[kind][2] * 0.5f, sizes[kind][0], sizes[kind][1], sizes[kind][2] },
                true, static_cast<float>(pickup.m_index * 37 % 360) * 0.01745f);
            chunk.m_pickups.push_back(AZStd::move(live));
        }

        if (chunk.m_tickets[PieceFrame].IsValid())
        {
            for (const Level0::Box& frame : layout.m_frames)
            {
                SpawnBox(chunk.m_tickets[PieceFrame], frame, true);
            }
        }
        if (chunk.m_tickets[PieceScreen].IsValid())
        {
            for (const Level0::Box& screen : layout.m_screens)
            {
                SpawnBox(chunk.m_tickets[PieceScreen], screen, true);
            }
        }

        chunk.m_pieces = m_spawnedPieces - piecesBefore;
        chunk.m_solids.assign(layout.m_walls.begin(), layout.m_walls.end());
        if (m_enablePillars)
        {
            for (const Level0::Box& pillar : layout.m_pillars)
            {
                chunk.m_solids.push_back(pillar);
            }
        }
        for (const Level0::Box& prop : layout.m_props)
        {
            chunk.m_solids.push_back(prop);
        }
        for (const Level0::Box& frame : layout.m_frames)
        {
            chunk.m_solids.push_back(frame);
        }
        for (const Level0::Box& blocker : layout.m_blockers)
        {
            chunk.m_solids.push_back(blocker);
        }
        chunk.m_walkables.assign(layout.m_walkables.begin(), layout.m_walkables.end());
        chunk.m_water.assign(layout.m_water.begin(), layout.m_water.end());
        chunk.m_drips.assign(layout.m_drips.begin(), layout.m_drips.end());
        AddSolidBodies(chunk);
        m_chunks.emplace(Key(chunkX, chunkY), AZStd::move(chunk));
    }

    void EndlessLevelComponent::SpawnBox(AzFramework::EntitySpawnTicket& ticket, const Level0::Box& box, bool stretch, float yawRadians,
        bool hum, int dress)
    {
        if (m_settings.m_catalog < 0)
        {
            // the hand-made levels' pieces already wear their own materials; their lights are only kept track of
            // (8: Level 1's Flickering puts them out)
            dress = dress == 3 ? 8 : -1;
        }
        ++m_spawnedPieces;
        const AZ::Vector3 translation(box.m_cx, box.m_cy, box.m_cz);
        const AZ::Vector3 scale(box.m_sx, box.m_sy, box.m_sz);

        AzFramework::SpawnAllEntitiesOptionalArgs args;
        args.m_preInsertionCallback =
            [translation, scale, stretch, yawRadians]([[maybe_unused]] AzFramework::EntitySpawnTicket::Id ticketId, AzFramework::SpawnableEntityContainerView view)
        {
            if (view.empty())
            {
                return;
            }
            // The first entity is the prefab's container: place it in the world.
            AZ::Entity* container = *view.begin();
            if (auto* transform = container->FindComponent<AzFramework::TransformComponent>())
            {
                AzFramework::TransformComponentConfiguration config;
                config.m_localTransform = AZ::Transform::CreateFromQuaternionAndTranslation(
                    AZ::Quaternion::CreateRotationZ(yawRadians), translation);
                config.m_worldTransform = config.m_localTransform;
                transform->SetConfiguration(config);
            }
            // Stretch the box piece(s) inside it to the wall/slab size.
            if (stretch)
            {
                for (AZ::Entity* entity : view)
                {
                    if (auto* nonUniformScale = entity->FindComponent<AzFramework::NonUniformScaleComponent>())
                    {
                        nonUniformScale->SetScale(scale);
                    }
                }
            }
        };
        if (dress >= 0 && !hum)
        {
            args.m_completionCallback =
                [this, dress]([[maybe_unused]] AzFramework::EntitySpawnTicket::Id ticketId, AzFramework::SpawnableConstEntityContainerView view)
            {
                for (const AZ::Entity* entity : view)
                {
                    DressEntity(entity->GetId(), dress);
                }
            };
        }
        if (hum)
        {
            // Decided per light from its position, so a light hums (or doesn't) the same way every time its chunk loads.
            const AZ::u64 seed = m_settings.m_seed ^ (static_cast<AZ::u64>(static_cast<AZ::s64>(box.m_cx * 4.0f)) * 0x9E3779B97F4A7C15ull)
                               ^ (static_cast<AZ::u64>(static_cast<AZ::s64>(box.m_cy * 4.0f)) * 0xC2B2AE3D27D4EB4Full);
            auto unit = [](AZ::u64 x)
            {
                x ^= x >> 33; x *= 0xff51afd7ed558ccdull; x ^= x >> 33; x *= 0xc4ceb9fe1a85ec53ull; x ^= x >> 33;
                return static_cast<float>(x >> 40) / static_cast<float>(1ull << 24);
            };
            const bool keep = unit(seed) < m_humShareField;
            const float delay = unit(seed + 1) * 4.0f;
            args.m_completionCallback =
                [this, keep, delay, dress]([[maybe_unused]] AzFramework::EntitySpawnTicket::Id ticketId, AzFramework::SpawnableConstEntityContainerView view)
            {
                for (const AZ::Entity* entity : view)
                {
                    if (dress >= 0)
                    {
                        DressEntity(entity->GetId(), dress);
                    }
                    const AZStd::string& name = entity->GetName();
                    if (name.size() < 4 || name.substr(name.size() - 4) != "Bulb")
                    {
                        continue;
                    }
                    // The bulbs' hum doesn't start by itself; kept ones start after their own delay.
                    MiniAudio::MiniAudioPlaybackRequestBus::Event(entity->GetId(), &MiniAudio::MiniAudioPlaybackRequests::Stop);
                    if (keep)
                    {
                        m_pendingHums.push_back(PendingHum{ entity->GetId(), delay, 0 });
                    }
                }
            };
        }
        AzFramework::SpawnableEntitiesInterface::Get()->SpawnAllEntities(ticket, AZStd::move(args));
    }

    void EndlessLevelComponent::SetUpCatalogLevel()
    {
        AZ::s64 number = 3;
        if (auto* registry = AZ::SettingsRegistry::Get())
        {
            registry->Get(number, "/NoclipProtocol/Level/Number");
        }
        number = AZStd::clamp<AZ::s64>(number, 3, Catalog::LevelCount - 1);
        const Catalog::Level& level = Catalog::Levels[number];
        Level0::ApplyCatalog(m_settings, static_cast<int>(number), level.m_layout, level.m_light);
        m_enablePillars = true;
        // The level's surfaces (Tools/Levels/make_catalog_levels.py writes them).
        static const char* const roles[3] = { "wall", "floor", "ceiling" };
        for (int i = 0; i < 3; ++i)
        {
            const AZStd::string assetPath = Catalog::Materials[number][i];
            (void)roles;
            m_dressMaterials[i] = AZ::Data::AssetId();
            AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_dressMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                assetPath.c_str(), AZ::Data::s_invalidAssetType, false);
            AZ_Warning("NoclipProtocol", m_dressMaterials[i].IsValid(), "Catalog level %d: '%s' not found", static_cast<int>(number), assetPath.c_str());
        }
        // Its lights: the colour, and brighter and farther-reaching under a higher ceiling (made for Level 0's 3 m).
        m_lightTint = AZ::Color(level.m_lightColor[0], level.m_lightColor[1], level.m_lightColor[2], 1.0f);
        const float reach = m_settings.m_ceilingHeight / 3.0f;
        static const float brightness[5] = { 1.3f, 1.0f, 0.75f, 0.55f, 0.4f };
        m_lightIntensityScale = brightness[m_settings.m_light] * reach * reach * (m_settings.m_layout == 3 ? 2.0f : 1.0f); // outdoors: daylight
        m_lightRadiusScale = reach;
        // Outdoors: the landmarks standing about, and how many of each (tree, house, street lamp) by the kind of place.
        for (auto& asset : m_landmarkAssets)
        {
            asset = {};
        }
        if (IsOutdoors() || AZStd::string(level.m_name) == "Attic Floorboards" || AZStd::string(level.m_name) == "The Petrified Garden" || AZStd::string(level.m_name) == "The Bunker Springs" || AZStd::string(level.m_name) == "An Empty Car Park" || AZStd::string(level.m_name) == "Timeless Airport" || AZStd::string(level.m_name) == "Roller Rockin' Pizza!" || AZStd::string(level.m_name) == "Corroding Retail Outlet")
        {
            static const char* const landmarks[LandmarkCount] = { "prefabs/landmarks/tree.spawnable", "prefabs/landmarks/house.spawnable",
                                                      "prefabs/landmarks/streetlamp.spawnable", "prefabs/landmarks/streetlamplit.spawnable",
                                                      "prefabs/landmarks/streetlampflicker.spawnable", "prefabs/foliage/grasspatchshort.spawnable",
                                                      "prefabs/foliage/grasspatchlong.spawnable", "prefabs/foliage/grasspatchdry.spawnable",
                                                      "prefabs/fields/wheatpatch.spawnable", "prefabs/fields/barleypatch.spawnable",
                                                      "prefabs/fields/fieldtree.spawnable", "prefabs/fields/fieldshrub.spawnable",
                                                      "prefabs/fields/barn.spawnable", "prefabs/fields/shed.spawnable",
                                                      "prefabs/city/glasstower.spawnable", "prefabs/city/officeblock.spawnable",
                                                      "prefabs/city/brickblock.spawnable", "prefabs/city/shoprow.spawnable",
                                                      "prefabs/city/billboard.spawnable", "prefabs/paradise/crimsongrasspatch.spawnable",
                                                      "prefabs/paradise/reachingtree.spawnable", "prefabs/paradise/waterfall.spawnable",
                                                      "prefabs/paradise/bones.spawnable", "prefabs/jungle/fernpatch.spawnable",
                                                      "prefabs/jungle/jungletree.spawnable", "prefabs/jungle/junglebush.spawnable",
                                                      "prefabs/jungle/sandtree.spawnable", "prefabs/attic/atticslope.spawnable",
                                                      "prefabs/attic/insulationpatch.spawnable", "prefabs/attic/glowboards.spawnable", "prefabs/glowcave/glowfungusblue.spawnable",
                                                      "prefabs/glowcave/glowfunguspink.spawnable", "prefabs/glowcave/glowbush.spawnable",
                                                      "prefabs/glowcave/ruincolumn.spawnable", "prefabs/glowcave/pottery.spawnable",
                                                      "prefabs/moon/headframe.spawnable", "prefabs/moon/shaftcollar.spawnable",
                                                      "prefabs/moon/plasticworks.spawnable", "prefabs/moon/moonrocks.spawnable",
                                                      "prefabs/springs/springfall.spawnable", "prefabs/springs/rockpile.spawnable",
                                                      "prefabs/virtue/stormstonekeep.spawnable", "prefabs/virtue/runestone.spawnable",
                                                      "prefabs/virtue/brokenstone.spawnable", "prefabs/virtue/mountain.spawnable",
                                                      "prefabs/hyperia/redtree.spawnable", "prefabs/hyperia/flowerpatch.spawnable",
                                                      "prefabs/hyperia/woodhouse.spawnable", "prefabs/hyperia/woodhut.spawnable",
                                                      "prefabs/hyperia/watchtower.spawnable", "prefabs/skeleton/hangingskeleton.spawnable",
                                                      "prefabs/carpark/ambulance.spawnable", "prefabs/carpark/hearse.spawnable", "prefabs/carpark/schoolbus.spawnable",
                                                      "prefabs/airport/checkinrow.spawnable", "prefabs/airport/baggagebelt.spawnable", "prefabs/airport/gatesign.spawnable",
                                                      "prefabs/airport/departureboard.spawnable", "prefabs/airport/travelator.spawnable",
                                                      "prefabs/orange/palm.spawnable", "prefabs/orange/fallenpalm.spawnable", "prefabs/orange/sailboat.spawnable",
                                                      "prefabs/forest/oaka.spawnable", "prefabs/forest/oakb.spawnable", "prefabs/forest/oakc.spawnable",
                                                      "prefabs/forest/undergrowth.spawnable", "prefabs/forest/pond.spawnable", "prefabs/forest/pondwater.spawnable",
                                                      "prefabs/forest/pathpiece.spawnable",
                                                      "prefabs/arcade/bowlinglane.spawnable", "prefabs/arcade/ballreturn.spawnable", "prefabs/arcade/revolvingdoor.spawnable",
                                                      "prefabs/arcade/pizzacounter.spawnable", "prefabs/arcade/neonplanet.spawnable",
                                                      "prefabs/blacklake/telegraphpole.spawnable", "prefabs/blacklake/pylon.spawnable", "prefabs/blacklake/sunkenroof.spawnable",
                                                      "prefabs/blacklake/pier.spawnable", "prefabs/blacklake/deadbush.spawnable", "prefabs/blacklake/tarflame.spawnable",
                                                      "prefabs/interest/pillara.spawnable", "prefabs/interest/pillarb.spawnable", "prefabs/interest/pillarc.spawnable",
                                                      "prefabs/interest/spireisland.spawnable", "prefabs/interest/stackedhouses.spawnable", "prefabs/interest/blackpier.spawnable",
                                                      "prefabs/interest/whirlpool.spawnable",
                                                      "prefabs/waterworld/domefacade.spawnable", "prefabs/waterworld/ticketbooth.spawnable", "prefabs/waterworld/foodstand.spawnable",
                                                      "prefabs/waterworld/restroomhut.spawnable", "prefabs/waterworld/parksign.spawnable", "prefabs/waterworld/ferriswheel.spawnable",
                                                      "prefabs/waterworld/bigtank.spawnable", "prefabs/waterworld/piperun.spawnable",
                                                      "prefabs/outlet/storefront.spawnable", "prefabs/outlet/acidpuddle.spawnable", "prefabs/outlet/blacksteam.spawnable",
                                                      "prefabs/outlet/frontwindow.spawnable",
                                                      "prefabs/abyss/tower.spawnable", "prefabs/abyss/hqtower.spawnable", "prefabs/abyss/fireescape.spawnable",
                                                      "prefabs/abyss/voidbird.spawnable",
                                                      "prefabs/desert/dune.spawnable", "prefabs/desert/ruinwalls.spawnable", "prefabs/desert/ruinarch.spawnable",
                                                      "prefabs/desert/temple.spawnable", "prefabs/desert/oasis.spawnable", "prefabs/desert/oasiswater.spawnable",
                                                      "prefabs/adderwood/giantpine.spawnable", "prefabs/adderwood/giantoak.spawnable", "prefabs/adderwood/hollowtree.spawnable",
                                                      "prefabs/adderwood/mushrooms.spawnable", "prefabs/adderwood/megalith.spawnable", "prefabs/adderwood/mosslog.spawnable",
                                                      "prefabs/sunset/beachvilla.spawnable", "prefabs/sunset/hotel.spawnable", "prefabs/sunset/farmhouse.spawnable",
                                                      "prefabs/sunset/loungers.spawnable",
                                                      "prefabs/trenches/revetment.spawnable", "prefabs/trenches/duckboards.spawnable", "prefabs/trenches/barbedwire.spawnable",
                                                      "prefabs/trenches/mortar.spawnable", "prefabs/trenches/dugout.spawnable",
                                                      "prefabs/highway/lanemarks.spawnable", "prefabs/highway/guardrail.spawnable", "prefabs/highway/overheadsign.spawnable",
                                                      "prefabs/highway/milemarker.spawnable", "prefabs/highway/scrub.spawnable",
                                                      "prefabs/forge/level1/crate.spawnable", "prefabs/forge/level1/rations.spawnable", "prefabs/forge/level1/bulb.spawnable",
                                                      "prefabs/forge/level1/pipes.spawnable", "prefabs/forge/level1/mattress.spawnable", "prefabs/forge/level1/cloth.spawnable" };
            for (int i = 0; i < LandmarkCount; ++i)
            {
                AZ::Data::AssetId id;
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(id, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath, landmarks[i],
                    azrtti_typeid<AzFramework::Spawnable>(), false);
                if (id.IsValid())
                {
                    m_landmarkAssets[i] = AZ::Data::AssetManager::Instance().GetAsset<AzFramework::Spawnable>(id, AZ::Data::AssetLoadBehavior::PreLoad);
                }
            }
            AZStd::string name = level.m_name;
            for (char& ch : name) { ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch))); }
            const bool town = name.find("suburb") != AZStd::string::npos || name.find("city") != AZStd::string::npos ||
                              name.find("construction") != AZStd::string::npos || name.find("docks") != AZStd::string::npos ||
                              name.find("rooftop") != AZStd::string::npos || name.find("motion") != AZStd::string::npos ||
                              name.find("carnival") != AZStd::string::npos || name.find("window") != AZStd::string::npos;
            const bool bare = name.find("plains") != AZStd::string::npos || name.find("beach") != AZStd::string::npos ||
                              name.find("void") != AZStd::string::npos || name.find("snow") != AZStd::string::npos;
            m_landmarkShare[0] = town ? 15 : (bare ? 70 : 80);
            m_landmarkShare[1] = town ? 55 : (bare ? 10 : 12);
            // The level's own recipe (its wiki page): trees and houses in every hundred landmarks, the rest street lamps.
            if (number < Catalog::RecipeCount && Catalog::Recipes[number].m_trees >= 0)
            {
                m_landmarkShare[0] = Catalog::Recipes[number].m_trees;
                m_landmarkShare[1] = AZStd::max(0, Catalog::Recipes[number].m_houses);
            }
        }
        // Hand-built outdoor scenes from the Backrooms wiki (the owner, Nov 28: "make them look exactly like them").
        m_settings.m_scene = 0;
        for (auto& id : m_sceneMaterials)
        {
            id = AZ::Data::AssetId();
        }
        if (AZStd::string(level.m_name).find("Suburbs") != AZStd::string::npos)
        {
            m_settings.m_scene = 1;
            static const char* const scene[3] = { "assets/materials/outdoor/suburb_road.azmaterial",
                "assets/materials/outdoor/suburb_sidewalk.azmaterial", "assets/materials/outdoor/suburb_lawn.azmaterial" };
            for (int i = 0; i < 3; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
                AZ_Warning("NoclipProtocol", m_sceneMaterials[i].IsValid(), "Suburb: '%s' not found", scene[i]);
            }
        }
        else if (AZStd::string(level.m_name).find("Endless City") != AZStd::string::npos)
        {
            // Level 11, the wiki's "The City That Never Sleeps" (Level0Layout BuildCity): the suburb's asphalt and paving.
            m_settings.m_scene = 3;
            static const char* const scene[3] = { "assets/materials/outdoor/suburb_road.azmaterial",
                "assets/materials/outdoor/suburb_sidewalk.azmaterial", "assets/materials/outdoor/suburb_lawn.azmaterial" };
            for (int i = 0; i < 3; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name) == "The Roller Rink")
        {
            m_settings.m_scene = 23; // Level 31 (Level0Layout BuildFacilityGrid, style 31)
        }
        else if (AZStd::string(level.m_name) == "Forest of the Skeleton Queen")
        {
            m_settings.m_scene = 24; // Level 32 (Level0Layout BuildSkeletonForest)
        }
        else if (AZStd::string(level.m_name) == "Sewer System")
        {
            m_settings.m_scene = 26; // Level 34 (Level0Layout BuildSewer): its channels are dark sewer water
            static const char* const scene[3] = { "assets/materials/outdoor/field_road.azmaterial",
                "assets/materials/outdoor/field_soil.azmaterial", "assets/materials/outdoor/sewer_water.azmaterial" };
            for (int i = 0; i < 3; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name) == "Fold Point")
        {
            m_settings.m_scene = 31; // Level 38 (Level0Layout GenerateChunk: pieces of Levels 0-37); the sewer's water dark
            static const char* const scene[3] = { "assets/materials/outdoor/field_road.azmaterial",
                "assets/materials/outdoor/field_soil.azmaterial", "assets/materials/outdoor/sewer_water.azmaterial" };
            for (int i = 0; i < 3; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name) == "The moribund Highway")
        {
            m_settings.m_scene = 43; // Level 50 (Level0Layout BuildHighway): the road, the stopped cars, the desert
            static const char* const scene[2] = { "assets/materials/outdoor/suburb_road.azmaterial", "assets/materials/outdoor/field_road.azmaterial" };
            for (int i = 0; i < 2; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name) == "The Unfilled River of Phlegethon")
        {
            m_settings.m_scene = 42; // Level 49 (Level0Layout BuildTrenches): the trenches, the dugouts, no man's land
            static const char* const scene[3] = { "assets/materials/outdoor/field_soil.azmaterial", "", "assets/materials/outdoor/puddle_water.azmaterial" };
            for (int i = 0; i < 3; ++i)
            {
                if (scene[i][0] == 0) { continue; }
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name) == "The Sunset Beach")
        {
            m_settings.m_scene = 41; // Level 48 (Level0Layout BuildSunsetBeach): the sea, the beach, the houses, the forest
            static const char* const scene[3] = { "assets/materials/outdoor/field_soil.azmaterial", "", "assets/materials/outdoor/sea_water.azmaterial" };
            for (int i = 0; i < 3; ++i)
            {
                if (scene[i][0] == 0) { continue; }
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name) == "The Adderwood")
        {
            m_settings.m_scene = 40; // Level 47 (Level0Layout BuildAdderwood): the old forest, its trail, streams, the stone ring
            AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[2], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                "assets/materials/outdoor/field_water.azmaterial", AZ::Data::s_invalidAssetType, false);
        }
        else if (AZStd::string(level.m_name) == "Arabian Desert")
        {
            m_settings.m_scene = 39; // Level 46 (Level0Layout BuildDesert): dunes, ruins, the temple, oases
        }
        else if (AZStd::string(level.m_name) == "Abyss Inc.")
        {
            m_settings.m_scene = 38; // Level 45 (Level0Layout BuildAbyssInc): towers in the void, fire escapes between them
        }
        else if (AZStd::string(level.m_name) == "Corroding Retail Outlet")
        {
            m_settings.m_scene = 37; // Level 44 (Level0Layout BuildRetailOutlet): the shops, the concourses, the acid
        }
        else if (AZStd::string(level.m_name) == "Water World")
        {
            m_settings.m_scene = 36; // Level 43 (Level0Layout BuildWaterWorld): the park, the main building, the staff halls, Water World
            static const char* const scene[4] = { "assets/materials/outdoor/waterworld_tile.azmaterial", "assets/materials/outdoor/suburb_sidewalk.azmaterial",
                "assets/materials/outdoor/pool_water.azmaterial", "" };
            for (int i = 0; i < 3; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name) == "a place of interest")
        {
            m_settings.m_scene = 35; // Level 42 (Level0Layout BuildPlaceOfInterest): plains, the abyss and its spires, the black ocean
            static const char* const scene[4] = { "", "assets/materials/outdoor/interest_depth.azmaterial", "assets/materials/outdoor/interest_ocean.azmaterial", "" };
            for (int i = 1; i < 3; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name) == "The Black Lake")
        {
            m_settings.m_scene = 34; // Level 41 (Level0Layout BuildBlackLake): the round tar lake in the charcoal desert
            static const char* const scene[4] = { "", "assets/materials/outdoor/blacklake_depth.azmaterial", "assets/materials/outdoor/blacklake_tar.azmaterial", "" };
            for (int i = 1; i < 3; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name) == "Roller Rockin' Pizza!")
        {
            m_settings.m_scene = 33; // Level 40 (Level0Layout BuildPizzaArcade): arcade halls, bowling, the back rooms
        }
        else if (AZStd::string(level.m_name) == "Enchanted Forest")
        {
            m_settings.m_scene = 32; // Level 39 (Level0Layout BuildEnchantedForest): paths, oaks and ponds are all models
        }
        else if (AZStd::string(level.m_name) == "The Polluted Orange")
        {
            m_settings.m_scene = 30; // Level 38 (Level0Layout BuildOrangeTown): brick walkways, the deep sea round the town
            static const char* const scene[4] = { "assets/materials/catalog/brick_56f1cb45.azmaterial",
                "assets/materials/outdoor/pool_depth.azmaterial", "assets/materials/outdoor/sea_water.azmaterial", "" };
            for (int i = 0; i < 3; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name) == "The Poolrooms")
        {
            m_settings.m_scene = 29; // Level 37 (Level0Layout BuildPoolrooms): its pools' still surface, depth, bottoms
            static const char* const scene[4] = { "assets/materials/outdoor/puddle_water.azmaterial",
                "assets/materials/outdoor/pool_depth.azmaterial", "assets/materials/outdoor/pool_water.azmaterial",
                "assets/materials/outdoor/pool_caustics.azmaterial" };
            for (int i = 0; i < 4; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name) == "Timeless Airport")
        {
            m_settings.m_scene = 28; // Level 36 (Level0Layout BuildAirport): concourses, gate lounges, check-in halls
        }
        else if (AZStd::string(level.m_name) == "An Empty Car Park")
        {
            m_settings.m_scene = 27; // Level 35 (Level0Layout BuildEmptyCarPark): six floors, fixed size, round it the abyss
        }
        else if (AZStd::string(level.m_name) == "The Infinite Mall")
        {
            m_settings.m_scene = 25; // Level 33 (Level0Layout BuildFacilityGrid, style 33)
        }
        else if (AZStd::string(level.m_name) == "Shifted Beyond Reality")
        {
            // Level 30, the wiki's floating islands (Level0Layout BuildIslands): no ground between them.
            m_settings.m_scene = 22;
        }
        else if (AZStd::string(level.m_name) == "Hyperian")
        {
            // Level 29, the wiki's island (Level0Layout BuildHyperia): towns, fields, red trees, flowers.
            m_settings.m_scene = 21;
        }
        else if (AZStd::string(level.m_name) == "Final Virtue")
        {
            // Level 28, the wiki's safe zone (Level0Layout BuildVirtue): not endless; grass, the keep, the circle,
            // mountains, the tar beyond.
            m_settings.m_scene = 20;
            static const char* const scene[3] = { "assets/materials/outdoor/field_road.azmaterial",
                "assets/materials/outdoor/field_soil.azmaterial", "assets/materials/outdoor/tar.azmaterial" };
            for (int i = 0; i < 3; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name) == "The Bunker Springs")
        {
            // Level 27, the wiki's spring cave (Level0Layout BuildSprings): not endless; the spring pool is water.
            m_settings.m_scene = 19;
            static const char* const scene[3] = { "assets/materials/outdoor/field_road.azmaterial",
                "assets/materials/outdoor/field_soil.azmaterial", "assets/materials/outdoor/field_water.azmaterial" };
            for (int i = 0; i < 3; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name) == "The SS Fun =)")
        {
            // Level 26, the wiki's cruise liner, its endless lower decks (Level0Layout BuildShip, style 26).
            m_settings.m_scene = 18;
        }
        else if (AZStd::string(level.m_name) == "The Quarter Hub")
        {
            // Level 25, the wiki's dead arcade (Level0Layout BuildFacilityGrid, style 25).
            m_settings.m_scene = 17;
        }
        else if (AZStd::string(level.m_name) == "The Moon")
        {
            // Level 24, the wiki's plastic Moon (Level0Layout BuildMoon): grey paint, mines, the works, a road.
            m_settings.m_scene = 16;
            static const char* const scene[3] = { "assets/materials/outdoor/suburb_road.azmaterial",
                "assets/materials/outdoor/suburb_sidewalk.azmaterial", "assets/materials/outdoor/field_water.azmaterial" };
            for (int i = 0; i < 3; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name) == "The Petrified Garden")
        {
            // Level 23, the wiki's glow rooms (Level0Layout BuildGlowCave): the caves, glowing growths, ruins.
            m_settings.m_scene = 15;
        }
        else if (AZStd::string(level.m_name) == "Ruins Left Behind")
        {
            // Level 22, the wiki's ruined car park (Level0Layout BuildCarPark).
            m_settings.m_scene = 14;
        }
        else if (AZStd::string(level.m_name) == "Numbered Doors")
        {
            // Level 21, the wiki's four halls of doors (Level0Layout BuildDoorHalls).
            m_settings.m_scene = 13;
        }
        else if (AZStd::string(level.m_name) == "Boreas Structure")
        {
            // Level 20, the wiki's waiting halls (Level0Layout BuildFacilityGrid, style 20).
            m_settings.m_scene = 12;
        }
        else if (AZStd::string(level.m_name) == "Attic Floorboards")
        {
            // Level 19, the wiki's attic (Level0Layout BuildAttic): sloping roofs at the walls, insulation, glowing boards.
            m_settings.m_scene = 11;
        }
        else if (AZStd::string(level.m_name) == "Memories")
        {
            // Level 18, the wiki's childhood memory (Level0Layout BuildFacilityGrid, style 18): a preschool.
            m_settings.m_scene = 10;
        }
        else if (AZStd::string(level.m_name) == "The Carrier")
        {
            // Level 17, the wiki's warship (Level0Layout BuildShip): passages, compartments, bulkheads, pipes.
            m_settings.m_scene = 9;
        }
        else if (AZStd::string(level.m_name) == "Altered Topography")
        {
            // Level 16, the wiki's rainforest (Level0Layout BuildJungle): the level's own grass floor under ferns and trees.
            m_settings.m_scene = 8;
        }
        else if (AZStd::string(level.m_name) == "Futuristic Halls")
        {
            // Level 15, the wiki's futuristic complex (Level0Layout BuildFacilityGrid): halls, engine rooms, labs.
            m_settings.m_scene = 7;
        }
        else if (AZStd::string(level.m_name) == "Paradise")
        {
            // Level 14, the wiki's "Paradise" (Level0Layout BuildParadise): dark soil, pools under the waterfalls.
            m_settings.m_scene = 6;
            static const char* const scene[3] = { "assets/materials/outdoor/field_road.azmaterial",
                "assets/materials/outdoor/field_soil.azmaterial", "assets/materials/outdoor/field_water.azmaterial" };
            for (int i = 0; i < 3; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
            }
        }
        else if (AZStd::string(level.m_name).find("Infinite Apartments") != AZStd::string::npos)
        {
            // Level 13, the wiki's "Infinite Apartments" (Level0Layout BuildApartments): corridors and flats, indoors.
            m_settings.m_scene = 5;
        }
        else if (AZStd::string(level.m_name).find("The Matrix") != AZStd::string::npos)
        {
            // Level 12, the wiki's "Matrix" (Level0Layout BuildVoid): the level's own white floor, nothing else.
            m_settings.m_scene = 4;
        }
        else if (AZStd::string(level.m_name).find("Wheat") != AZStd::string::npos)
        {
            // Level 10, the wiki's "Bumper Crop" (Level0Layout BuildFields): dirt roads, farmyard earth, still lakes.
            m_settings.m_scene = 2;
            static const char* const scene[3] = { "assets/materials/outdoor/field_road.azmaterial",
                "assets/materials/outdoor/field_soil.azmaterial", "assets/materials/outdoor/field_water.azmaterial" };
            for (int i = 0; i < 3; ++i)
            {
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_sceneMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    scene[i], AZ::Data::s_invalidAssetType, false);
                AZ_Warning("NoclipProtocol", m_sceneMaterials[i].IsValid(), "Fields: '%s' not found", scene[i]);
            }
        }
        // Level 9's street and yard props (Tools/Levels/make_suburb_props.py).
        m_suburbPropAssets.clear();
        m_suburbPropAssets.resize(Suburb::PropCount);
        for (int i = 0; (m_settings.m_scene == 1 || m_settings.m_scene == 3) && i < Suburb::PropCount; ++i)
        {
            AZ::Data::AssetId id;
            AZ::Data::AssetCatalogRequestBus::BroadcastResult(id, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath, Suburb::Props[i].m_prefab,
                azrtti_typeid<AzFramework::Spawnable>(), false);
            AZ_Warning("NoclipProtocol", id.IsValid(), "Suburb: '%s' not found", Suburb::Props[i].m_prefab);
            if (id.IsValid())
            {
                m_suburbPropAssets[i] = AZ::Data::AssetManager::Instance().GetAsset<AzFramework::Spawnable>(id, AZ::Data::AssetLoadBehavior::PreLoad);
            }
        }
        // Level 9's houses (Tools/Levels/make_houses.py, make_house_prefabs.py).
        static_assert(Suburb::HouseCount <= 6, "m_houseAssets is too small for SuburbHouses.h");
        for (int i = 0; i < Suburb::HouseCount; ++i)
        {
            m_houseAssets[i] = {};
            if (m_settings.m_scene != 1)
            {
                continue;
            }
            AZ::Data::AssetId id;
            AZ::Data::AssetCatalogRequestBus::BroadcastResult(id, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath, Suburb::Houses[i].m_prefab,
                azrtti_typeid<AzFramework::Spawnable>(), false);
            AZ_Warning("NoclipProtocol", id.IsValid(), "Suburb: '%s' not found", Suburb::Houses[i].m_prefab);
            if (id.IsValid())
            {
                m_houseAssets[i] = AZ::Data::AssetManager::Instance().GetAsset<AzFramework::Spawnable>(id, AZ::Data::AssetLoadBehavior::PreLoad);
            }
        }
        AZ_Printf("NoclipProtocol", "Catalog level %d: %s (layout %d, light %d, danger %d)", static_cast<int>(number), level.m_name,
            level.m_layout, level.m_light, level.m_danger);
    }

    namespace
    {
        //! A mesh entity in the game's own entity context (so the renderer's scene finds it), with a model and material.
        AZ::Entity* MakeSkyMesh(const char* name, const AZ::Data::AssetId& model, const AZ::Data::AssetId& material)
        {
            AZ::Entity* e = nullptr;
            AzFramework::GameEntityContextRequestBus::BroadcastResult(e, &AzFramework::GameEntityContextRequestBus::Events::CreateGameEntity, name);
            if (!e)
            {
                e = aznew AZ::Entity(name);
            }
            if (e->GetState() == AZ::Entity::State::Constructed)
            {
                e->Init();
            }
            if (e->GetState() == AZ::Entity::State::Active)
            {
                e->Deactivate();
            }
            e->CreateComponent<AzFramework::TransformComponent>();
            e->CreateComponent(AZ::Render::MeshComponentTypeId);
            e->CreateComponent(AZ::Render::MaterialComponentTypeId);
            e->Activate();
            AZ::Render::MeshComponentRequestBus::Event(e->GetId(), &AZ::Render::MeshComponentRequests::SetModelAssetId, model);
            AZ::Render::MaterialComponentRequestBus::Event(e->GetId(), &AZ::Render::MaterialComponentRequests::SetMaterialAssetIdOnDefaultSlot, material);
            return e;
        }

        void RemoveSkyMesh(AZ::Entity* e)
        {
            AzFramework::GameEntityContextRequestBus::Broadcast(&AzFramework::GameEntityContextRequestBus::Events::DestroyGameEntity, e->GetId());
        }
    }

    void EndlessLevelComponent::MakeSkyDisc(AZ::EntityId sun, bool moon)
    {
        RemoveSkyDisc();
        AZ::Transform sunTM = AZ::Transform::CreateIdentity();
        AZ::TransformBus::EventResult(sunTM, sun, &AZ::TransformBus::Events::GetWorldTM);
        m_skyDiscDirection = -sunTM.GetBasisY().GetNormalized(); // the light falls along +Y; the disc is where it comes from
        AZ::Data::AssetId model, material;
        AZ::Data::AssetCatalogRequestBus::BroadcastResult(model, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
            "models/sphere.fbx.azmodel", AZ::Data::s_invalidAssetType, false);
        AZ::Data::AssetCatalogRequestBus::BroadcastResult(material, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
            moon ? "assets/materials/outdoor/moon.azmaterial" : "assets/materials/outdoor/sun.azmaterial", AZ::Data::s_invalidAssetType, false);
        if (!model.IsValid() || !material.IsValid())
        {
            AZ_Warning("NoclipProtocol", false, "Sky disc: sphere model or %s material not found", moon ? "moon" : "sun");
            return;
        }
        m_skyDisc = MakeSkyMesh(moon ? "Moon" : "SunDisc", model, material);
        const AZ::EntityId id = m_skyDisc->GetId();
        (void)id;
        if (m_settings.m_scene == 16)
        {
            // Level 24: the model solar system hanging round the Moon, its plastic planets painted (lit by their own
            // paint, so they read against the dark), each a sphere that keeps its place round the eye like the Sun.
            struct Planet { float x, y, z, diameter; const char* material; };
            static const Planet planets[6] = {
                { 210.0f, 450.0f, 312.0f, 72.0f, "earth" }, { -350.0f, 325.0f, 228.0f, 40.0f, "mars" },
                { 450.0f, -150.0f, 390.0f, 168.0f, "jupiter" }, { -250.0f, -450.0f, 420.0f, 132.0f, "saturn" },
                { 100.0f, -550.0f, 180.0f, 60.0f, "uranus" }, { -550.0f, 50.0f, 270.0f, 58.0f, "neptune" } };
            AZ::Data::AssetId sphere;
            AZ::Data::AssetCatalogRequestBus::BroadcastResult(sphere, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                "models/sphere.fbx.azmodel", AZ::Data::s_invalidAssetType, false);
            int hung = 0;
            for (const Planet& p : planets)
            {
                AZ::Data::AssetId material;
                AZ::Data::AssetCatalogRequestBus::BroadcastResult(material, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                    AZStd::string::format("assets/materials/outdoor/planet_%s.azmaterial", p.material).c_str(), AZ::Data::s_invalidAssetType, false);
                if (!sphere.IsValid() || !material.IsValid())
                {
                    continue;
                }
                AZ::Entity* e = MakeSkyMesh(p.material, sphere, material);
                m_skyPlanets.push_back({ e, AZ::Vector3(p.x, p.y, p.z), p.diameter });
                ++hung;
            }
            AZ_Printf("NoclipProtocol", "Sky: %d plastic planets hung", hung);
        }
        if (m_settings.m_scene == 35)
        {
            // Level 42: a huge round mass sits very low and fills about half the sky; what it is, nobody knows.
            AZ::Data::AssetId sphere, mass;
            AZ::Data::AssetCatalogRequestBus::BroadcastResult(sphere, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                "models/sphere.fbx.azmodel", AZ::Data::s_invalidAssetType, false);
            AZ::Data::AssetCatalogRequestBus::BroadcastResult(mass, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                "assets/materials/outdoor/great_mass.azmaterial", AZ::Data::s_invalidAssetType, false);
            if (sphere.IsValid() && mass.IsValid())
            {
                m_skyPlanets.push_back({ MakeSkyMesh("GreatMass", sphere, mass), AZ::Vector3(380.0f, 640.0f, 70.0f), 1000.0f });
            }
        }
        UpdateSkyDisc();
        AZ_Printf("NoclipProtocol", "Sky disc: %s at %.2f %.2f %.2f", moon ? "moon" : "sun", m_skyDiscDirection.GetX(),
            m_skyDiscDirection.GetY(), m_skyDiscDirection.GetZ());
    }

    void EndlessLevelComponent::UpdateSkyDisc()
    {
        if (!m_skyDisc)
        {
            return;
        }
        AZ::Vector3 eye = AZ::Vector3::CreateZero();
        if (m_followEntity.IsValid())
        {
            AZ::TransformBus::EventResult(eye, m_followEntity, &AZ::TransformBus::Events::GetWorldTranslation);
        }
        // 700 m off (inside the camera's 1 km reach), drawn larger than life (about 1.5 degrees) as games do.
        constexpr float distance = 700.0f, diameter = 18.0f;
        AZ::Transform tm = AZ::Transform::CreateTranslation(eye + m_skyDiscDirection * distance);
        tm.SetUniformScale(diameter);
        if (m_settings.m_scene == 35) // Level 42's light has no source: no disc
        {
            tm = AZ::Transform::CreateTranslation(AZ::Vector3(0.0f, 0.0f, -2000.0f));
        }
        AZ::TransformBus::Event(m_skyDisc->GetId(), &AZ::TransformBus::Events::SetWorldTM, tm);
        for (const SkyPlanet& planet : m_skyPlanets)
        {
            AZ::Transform ptm = AZ::Transform::CreateTranslation(AZ::Vector3(eye.GetX(), eye.GetY(), 0.0f) + planet.m_offset);
            ptm.SetUniformScale(planet.m_diameter);
            AZ::TransformBus::Event(planet.m_entity->GetId(), &AZ::TransformBus::Events::SetWorldTM, ptm);
            AZ::TransformBus::Event(planet.m_entity->GetId(), &AZ::TransformBus::Events::SetLocalUniformScale, planet.m_diameter);
        }
    }

    void EndlessLevelComponent::RemoveSkyDisc()
    {
        if (m_skyDisc)
        {
            RemoveSkyMesh(m_skyDisc);
            m_skyDisc = nullptr;
        }
        for (SkyPlanet& planet : m_skyPlanets)
        {
            RemoveSkyMesh(planet.m_entity);
        }
        m_skyPlanets.clear();
    }

    void EndlessLevelComponent::MakeWaterFx()
    {
        RemoveWaterFx();
        AZ::Data::AssetId patch, sphere, drop;
        AZ::Data::AssetCatalogRequestBus::BroadcastResult(patch, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
            "assets/models/water/ripplepatch/ripplepatch.fbx.azmodel", AZ::Data::s_invalidAssetType, false);
        AZ::Data::AssetCatalogRequestBus::BroadcastResult(sphere, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
            "models/sphere.fbx.azmodel", AZ::Data::s_invalidAssetType, false);
        AZ::Data::AssetCatalogRequestBus::BroadcastResult(drop, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
            "assets/materials/outdoor/water_drop.azmaterial", AZ::Data::s_invalidAssetType, false);
        for (int i = 0; i < 4; ++i)
        {
            AZ::Data::AssetCatalogRequestBus::BroadcastResult(m_rippleMaterials[i], &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                AZStd::string::format("assets/materials/outdoor/ripple_%d.azmaterial", i).c_str(), AZ::Data::s_invalidAssetType, false);
        }
        AZ_Warning("NoclipProtocol", patch.IsValid() && m_rippleMaterials[0].IsValid(), "Water: the ripple patch or its materials not found");
        const AZ::Transform away = AZ::Transform::CreateTranslation(AZ::Vector3(0.0f, 0.0f, -500.0f));
        if (patch.IsValid() && m_rippleMaterials[0].IsValid())
        {
            m_ripples.resize(28);
            for (Ripple& r : m_ripples)
            {
                r.m_entity = MakeSkyMesh("Ripple", patch, m_rippleMaterials[0]);
                AZ::TransformBus::Event(r.m_entity->GetId(), &AZ::TransformBus::Events::SetWorldTM, away);
            }
        }
        // Two sheets of ripples drifting over all the water near the player, each its own way: the wiki's constant
        // small rippling (moving them is cheap; the water's own pieces stay still).
        AZ::Data::AssetId sheet;
        AZ::Data::AssetCatalogRequestBus::BroadcastResult(sheet, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
            "assets/models/water/watersheet/watersheet.fbx.azmodel", AZ::Data::s_invalidAssetType, false);
        for (int i = 0; i < 2; ++i)
        {
            AZ::Data::AssetId material;
            AZ::Data::AssetCatalogRequestBus::BroadcastResult(material, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath,
                i == 0 ? "assets/materials/outdoor/water_flow_a.azmaterial" : "assets/materials/outdoor/water_flow_b.azmaterial",
                AZ::Data::s_invalidAssetType, false);
            if (sheet.IsValid() && material.IsValid())
            {
                m_flowSheets[i] = MakeSkyMesh("WaterSheet", sheet, material);
            }
        }
        if (sphere.IsValid() && drop.IsValid())
        {
            for (int i = 0; i < 24; ++i)
            {
                AZ::Entity* e = MakeSkyMesh("Drop", sphere, drop);
                AZ::TransformBus::Event(e->GetId(), &AZ::TransformBus::Events::SetWorldTM, away);
                m_drops.push_back(e);
            }
        }
    }

    void EndlessLevelComponent::RemoveWaterFx()
    {
        for (Ripple& r : m_ripples)
        {
            if (r.m_entity) { RemoveSkyMesh(r.m_entity); }
        }
        m_ripples.clear();
        for (AZ::Entity* e : m_drops)
        {
            RemoveSkyMesh(e);
        }
        m_drops.clear();
        for (AZ::Entity*& e : m_flowSheets)
        {
            if (e) { RemoveSkyMesh(e); e = nullptr; }
        }
    }

    void EndlessLevelComponent::SpreadRipple(float x, float y, float z, float size, float life)
    {
        // The oldest one goes if they're all in use.
        Ripple* pick = nullptr;
        for (Ripple& r : m_ripples)
        {
            if (r.m_age < 0.0f) { pick = &r; break; }
            if (!pick || r.m_age / r.m_life > pick->m_age / pick->m_life) { pick = &r; }
        }
        if (!pick || !pick->m_entity)
        {
            return;
        }
        pick->m_age = 0.0f;
        pick->m_life = life;
        pick->m_size = size;
        pick->m_stage = -1;
        AZ::TransformBus::Event(pick->m_entity->GetId(), &AZ::TransformBus::Events::SetWorldTM,
            AZ::Transform::CreateTranslation(AZ::Vector3(x, y, z)) * AZ::Transform::CreateUniformScale(0.05f));
    }

    void EndlessLevelComponent::UpdateWaterFx(float deltaTime)
    {
        const bool want = (!m_outdoorLevel && m_settings.m_scene == 29) || m_settings.m_scene == 30 || m_settings.m_scene == 32 || m_settings.m_scene == 34 || m_settings.m_scene == 35 || m_settings.m_scene == 36; // 32: the forest ponds; 34: the tar; 35: the black ocean; 36: the drips
        if (!want)
        {
            if (!m_ripples.empty() || !m_drops.empty() || m_flowSheets[0]) { RemoveWaterFx(); }
            return;
        }
        if (m_ripples.empty() && m_drops.empty() && !m_flowSheets[0])
        {
            MakeWaterFx();
        }
        m_waterClock += deltaTime;
        AZ::Vector3 me = AZ::Vector3::CreateZero();
        if (m_followEntity.IsValid())
        {
            AZ::TransformBus::EventResult(me, m_followEntity, &AZ::TransformBus::Events::GetWorldTranslation);
        }
        // The drifting sheets: 60 m across round the player (snapped to the 2 m tile, so the pattern never jumps), at
        // the surface, sliding slowly, the two different ways.
        for (int i = 0; i < 2; ++i)
        {
            if (!m_flowSheets[i]) { continue; }
            if (m_settings.m_scene == 32 || m_settings.m_scene == 34 || m_settings.m_scene == 35 || m_settings.m_scene == 36) // the forest's ponds lie still, the tar oozes: only what you do moves them
            {
                AZ::TransformBus::Event(m_flowSheets[i]->GetId(), &AZ::TransformBus::Events::SetWorldTM,
                    AZ::Transform::CreateTranslation(AZ::Vector3(0.0f, 0.0f, -500.0f)));
                continue;
            }
            const float dx = std::fmod(m_waterClock * (i == 0 ? 0.045f : -0.031f), 2.0f);
            const float dy = std::fmod(m_waterClock * (i == 0 ? 0.021f : 0.038f), 2.0f);
            const float x = std::floor(me.GetX() / 2.0f) * 2.0f + dx, y = std::floor(me.GetY() / 2.0f) * 2.0f + dy;
            AZ::TransformBus::Event(m_flowSheets[i]->GetId(), &AZ::TransformBus::Events::SetWorldTM,
                AZ::Transform::CreateTranslation(AZ::Vector3(x, y, i == 0 ? -0.043f : -0.041f)) * AZ::Transform::CreateUniformScale(60.0f));
        }
        // The player in the water: a big ring going in, rings behind as they swim, a slow one now and then treading water.
        bool swimming = false, wading = false;
        if (auto* registry = AZ::SettingsRegistry::Get())
        {
            registry->Get(swimming, "/NoclipProtocol/Player/Swimming");
            registry->Get(wading, "/NoclipProtocol/Player/Wading");
        }
        swimming = swimming || wading; // wading through the flooded floors disturbs the water too, a little less
        float surface = 0.0f;
        const bool overWater = EndlessLevelComponent::WaterAt(AZ::Vector3(me.GetX(), me.GetY(), -0.2f), surface);
        m_swimRippleWait -= deltaTime;
        if (swimming && overWater)
        {
            const float moved = (me - m_lastSwimAt).GetLength() / AZStd::max(deltaTime, 0.001f);
            if (!m_wasSwimming)
            {
                SpreadRipple(me.GetX(), me.GetY(), surface + 0.02f, wading ? 2.2f : 4.0f, 2.6f); // the splash going in
                SpreadRipple(me.GetX(), me.GetY(), surface + 0.021f, wading ? 1.2f : 2.2f, 1.8f);
                m_swimRippleWait = 0.4f;
            }
            else if (m_swimRippleWait <= 0.0f)
            {
                const bool moving = moved > 0.4f;
                SpreadRipple(me.GetX(), me.GetY(), surface + 0.02f, moving ? 2.0f : 1.3f, moving ? 1.6f : 2.2f);
                m_swimRippleWait = moving ? 0.45f : 2.4f;
            }
        }
        m_wasSwimming = swimming && overWater;
        m_lastSwimAt = me;
        // Drips: the nearest ones, each a drop growing on the ceiling, letting go, falling, and a ring where it lands.
        struct Near { const Level0::ChunkLayout::Drip* drip; float distance; };
        AZStd::vector<Near> near;
        int cx = 0, cy = 0;
        Level0::WorldToChunk(m_settings, me.GetX(), me.GetY(), cx, cy);
        for (int dy = -1; dy <= 1; ++dy)
        {
            for (int dx = -1; dx <= 1; ++dx)
            {
                auto it = m_chunks.find(Key(cx + dx, cy + dy));
                if (it == m_chunks.end()) { continue; }
                for (const Level0::ChunkLayout::Drip& d : it->second.m_drips)
                {
                    const float dist = std::hypot(d.m_x - me.GetX(), d.m_y - me.GetY());
                    if (dist < 30.0f) { near.push_back({ &d, dist }); }
                }
            }
        }
        AZStd::sort(near.begin(), near.end(), [](const Near& a, const Near& b) { return a.distance < b.distance; });
        const AZ::Transform away = AZ::Transform::CreateTranslation(AZ::Vector3(0.0f, 0.0f, -500.0f));
        for (size_t i = 0; i < m_drops.size(); ++i)
        {
            if (i >= near.size())
            {
                AZ::TransformBus::Event(m_drops[i]->GetId(), &AZ::TransformBus::Events::SetWorldTM, away);
                continue;
            }
            const Level0::ChunkLayout::Drip& d = *near[i].drip;
            const float fall = std::sqrt(2.0f * AZStd::max(0.1f, d.m_top - d.m_bottom) / 9.81f);
            const float period = AZStd::max(d.m_period, fall + 0.5f);
            const float t = std::fmod(m_waterClock + d.m_phase, period);
            const float before = std::fmod(m_waterClock - deltaTime + d.m_phase + period, period);
            const float hang = period - fall;
            AZ::Vector3 at(d.m_x, d.m_y, d.m_top);
            AZ::Vector3 scale(0.012f, 0.012f, 0.014f);
            if (t < hang)
            {
                const float grow = t / hang; // the drop swelling on the ceiling
                scale = AZ::Vector3(0.004f + 0.009f * grow, 0.004f + 0.009f * grow, 0.005f + 0.012f * grow);
                at.SetZ(d.m_top - scale.GetZ() * 0.5f);
            }
            else
            {
                const float f = t - hang;
                at.SetZ(d.m_top - 0.5f * 9.81f * f * f);
                const float speed = 9.81f * f;
                scale = AZ::Vector3(0.011f, 0.011f, 0.014f + AZStd::min(0.05f, speed * 0.004f)); // drawn out by its speed
            }
            if (before > t && d.m_bottom < -0.01f) // it wrapped: it just landed, in a pool
            {
                SpreadRipple(d.m_x, d.m_y, d.m_bottom + 0.025f, 0.9f, 1.4f);
            }
            // the sphere model is 1 m across: a drop is round, about 2 cm (a little longer while it falls, read as size)
            AZ::TransformBus::Event(m_drops[i]->GetId(), &AZ::TransformBus::Events::SetWorldTM,
                AZ::Transform::CreateTranslation(at) * AZ::Transform::CreateUniformScale(scale.GetX() + scale.GetZ() * 0.5f));
        }
        // The ripples: spreading and fading in four steps, then gone.
        for (Ripple& r : m_ripples)
        {
            if (r.m_age < 0.0f || !r.m_entity) { continue; }
            r.m_age += deltaTime;
            if (r.m_age >= r.m_life)
            {
                r.m_age = -1.0f;
                AZ::TransformBus::Event(r.m_entity->GetId(), &AZ::TransformBus::Events::SetWorldTM, away);
                continue;
            }
            const float k = r.m_age / r.m_life;
            const int stage = AZStd::min(3, static_cast<int>(k * 4.0f));
            if (stage != r.m_stage)
            {
                r.m_stage = stage;
                if (m_rippleMaterials[stage].IsValid())
                {
                    AZ::Render::MaterialComponentRequestBus::Event(r.m_entity->GetId(),
                        &AZ::Render::MaterialComponentRequests::SetMaterialAssetIdOnDefaultSlot, m_rippleMaterials[stage]);
                }
            }
            AZ::TransformBus::Event(r.m_entity->GetId(), &AZ::TransformBus::Events::SetLocalUniformScale,
                0.15f + (r.m_size - 0.15f) * std::pow(k, 0.55f));
        }
    }

    void EndlessLevelComponent::SetUpOutdoors(float deltaTime)
    {
        m_outdoorTries += deltaTime;
        AZ::EntityId sun, sky, environment;
        AZ::ComponentApplicationBus::Broadcast(&AZ::ComponentApplicationRequests::EnumerateEntities, [&](AZ::Entity* entity)
        {
            if (entity->GetState() != AZ::Entity::State::Active)
            {
                return;
            }
            const AZStd::string& name = entity->GetName();
            if (name == "Sun") { sun = entity->GetId(); }
            else if (name == "Global Sky") { sky = entity->GetId(); }
            else if (name == "Atom Default Environment") { environment = entity->GetId(); }
        });
        if ((!sun.IsValid() || !sky.IsValid()) && m_outdoorTries < 5.0f)
        {
            return; // not active yet
        }
        m_outdoorSet = true;
        const Catalog::Level& level = Catalog::Levels[AZStd::clamp(m_settings.m_catalog, 0, Catalog::LevelCount - 1)];
        const int mood = AZStd::clamp(level.m_outdoorMood, 0, 2);
        // Day: a white sun high up; dusk: low and orange; night: a faint blue moon. The sky dims to match.
        static const float sunLux[3] = { 4.0f, 1.6f, 0.12f };
        static const float sunPitch[3] = { -55.0f, -14.0f, -40.0f };
        static const float skyExposure[3] = { 0.0f, -2.5f, -9.0f };
        static const float iblExposure[3] = { 0.0f, -1.5f, -6.0f };
        static const float compensation[3] = { 0.0f, 0.3f, 1.2f };
        static const AZ::Color sunColor[3] = { AZ::Color(1.0f, 0.97f, 0.9f, 1.0f), AZ::Color(1.0f, 0.62f, 0.38f, 1.0f),
                                               AZ::Color(0.55f, 0.65f, 1.0f, 1.0f) };
        // The suburb (the wiki): midnight, darker than any other night, the streets lit only by the few lamps that work.
        const bool midnight = m_settings.m_scene == 1;
        // Level 10 (the wiki): a flat grey overcast, always day: soft light, a dull sky, no sun to be seen.
        const bool white = m_settings.m_scene == 4; // Level 12's white abyss: sky, floor and fog one even white
        const bool overcast = m_settings.m_scene == 2 || m_settings.m_scene == 3 || m_settings.m_scene == 20 || white; // and Level 11's city: a grey day
        const bool moonlit = m_settings.m_scene == 6; // Level 14: a bright full moon over Paradise, so the crimson shows
        const bool space = m_settings.m_scene == 16; // Level 24: a dark sky round the planets, the Sun's lamp bright
        const float moonLux = midnight ? 0.025f : (moonlit ? 0.45f : white ? 2.2f : (overcast ? 1.6f : sunLux[mood]));
        const float skyEv = midnight ? -13.0f : (m_settings.m_scene == 20 ? -4.5f : space ? -9.0f : white ? 0.8f : (overcast ? -2.2f : skyExposure[mood]));
        const float iblEv = midnight ? -8.5f : ((m_settings.m_scene == 32 || m_settings.m_scene == 40 || m_settings.m_scene == 42) ? 0.6f : iblExposure[mood]); // Level 39: the dusk sky's glow reaching down through the oaks, so the shaded floor still reads
        const bool canopy = m_settings.m_scene == 8 || m_settings.m_scene == 32 || m_settings.m_scene == 40 || m_settings.m_scene == 42; // and Level 39's oaks, Level 47's old forest, Level 49's trench floors; Level 16: the rainforest floor in deep shade under the canopy
        const float exposureEv = midnight ? 0.8f : (m_settings.m_scene == 31 ? 1.2f : m_settings.m_scene == 20 ? 0.9f : space ? -1.5f : canopy ? 1.8f : moonlit ? 1.6f : white ? -0.7f : compensation[mood]);
        if (sun.IsValid())
        {
            AZ::Render::DirectionalLightRequestBus::Event(sun, &AZ::Render::DirectionalLightRequests::SetColor,
                midnight ? AZ::Color(0.45f, 0.55f, 0.75f, 1.0f) : (moonlit ? AZ::Color(0.85f, 0.88f, 1.0f, 1.0f) : (m_settings.m_scene == 20 ? AZ::Color(0.62f, 0.72f, 1.0f, 1.0f) : sunColor[mood])));
            AZ::Render::DirectionalLightRequestBus::Event(sun,
                static_cast<void (AZ::Render::DirectionalLightRequests::*)(float)>(&AZ::Render::DirectionalLightRequests::SetIntensity), moonLux);
            const float yaw = AZ::DegToRad(static_cast<float>((level.m_number * 47) % 360));
            AZ::TransformBus::Event(sun, &AZ::TransformBus::Events::SetWorldRotationQuaternion,
                AZ::Quaternion::CreateRotationZ(yaw) * AZ::Quaternion::CreateRotationX(AZ::DegToRad(sunPitch[mood])));
        }
        if (sky.IsValid())
        {
            AZ::Render::HDRiSkyboxRequestBus::Event(sky, &AZ::Render::HDRiSkyboxRequests::SetExposure, skyEv);
            AZ::Render::ImageBasedLightComponentRequestBus::Event(sky, &AZ::Render::ImageBasedLightComponentRequests::SetExposure, iblEv);
        }
        if (environment.IsValid())
        {
            // Fog: the level's own colour and how far you can see (Levels/catalog.py).
            const float far = AZStd::max(level.m_fogDistance, 20.0f);
            AZ::Render::DeferredFogRequestsBus::Event(environment, &AZ::Render::DeferredFogRequests::SetFogColor,
                AZ::Vector3(level.m_fogColor[0], level.m_fogColor[1], level.m_fogColor[2]));
            AZ::Render::DeferredFogRequestsBus::Event(environment, &AZ::Render::DeferredFogRequests::SetFogStartDistance, far * 0.4f);
            AZ::Render::DeferredFogRequestsBus::Event(environment, &AZ::Render::DeferredFogRequests::SetFogEndDistance, far);
            AZ::Render::DeferredFogRequestsBus::Event(environment, &AZ::Render::DeferredFogRequests::SetFogMaxHeight, 60.0f);
            AZ::Render::ExposureControlRequestBus::Event(environment, &AZ::Render::ExposureControlRequests::SetManualCompensation, exposureEv);
        }
        if (sun.IsValid())
        {
            if (!overcast)
            {
                MakeSkyDisc(sun, mood == 2 || midnight);
            }
        }
        AZ_Printf("NoclipProtocol", "Outdoors: level %d, mood %d (sun %s, sky %s)", level.m_number, mood, sun.IsValid() ? "yes" : "no",
            sky.IsValid() ? "yes" : "no");
    }

    void EndlessLevelComponent::DressEntity(AZ::EntityId id, int dress)
    {
        if (dress == 8)
        {
            float intensity = 0.0f;
            AZ::Render::AreaLightRequestBus::EventResult(intensity, id, &AZ::Render::AreaLightRequests::GetIntensity);
            if (m_settings.m_style == 2 && intensity > 0.0f)
            {
                // Level 2's lights: white or orange, and violet emergency ones here and there (the wiki)
                AZ::Vector3 at = AZ::Vector3::CreateZero();
                AZ::TransformBus::EventResult(at, id, &AZ::TransformBus::Events::GetWorldTranslation);
                const uint32_t h = static_cast<uint32_t>(static_cast<int>(std::floor(at.GetX())) * 73856093) ^ static_cast<uint32_t>(static_cast<int>(std::floor(at.GetY())) * 19349663);
                const uint32_t pick = (h >> 7) % 100;
                if (pick < 9)
                {
                    AZ::Render::AreaLightRequestBus::Event(id, &AZ::Render::AreaLightRequests::SetColor, AZ::Color(0.55f, 0.25f, 1.0f, 1.0f));
                }
                else if (pick < 42)
                {
                    AZ::Render::AreaLightRequestBus::Event(id, &AZ::Render::AreaLightRequests::SetColor, AZ::Color(1.0f, 0.62f, 0.3f, 1.0f));
                }
            }
            if (m_settings.m_style == 0 && intensity > 0.0f)
            {
                // Level 0's Red Rooms: the light shifts red
                AZ::Vector3 at = AZ::Vector3::CreateZero();
                AZ::TransformBus::EventResult(at, id, &AZ::TransformBus::Events::GetWorldTranslation);
                int cx = 0, cy = 0;
                Level0::WorldToChunk(m_settings, at.GetX(), at.GetY(), cx, cy);
                if (Level0::Level0Zone(m_settings, cx, cy) == 5)
                {
                    AZ::Render::AreaLightRequestBus::Event(id, &AZ::Render::AreaLightRequests::SetColor, AZ::Color(1.0f, 0.22f, 0.16f, 1.0f));
                }
            }
            m_hallLights.push_back({ id, intensity });
            if (m_blackout)
            {
                AZ::Render::AreaLightRequestBus::Event(id, static_cast<void (AZ::Render::AreaLightRequests::*)(float)>(&AZ::Render::AreaLightRequests::SetIntensity), 0.0f);
                AZ::Render::MeshComponentRequestBus::Event(id, &AZ::Render::MeshComponentRequests::SetVisibility, false);
            }
            return;
        }
        if (dress >= 4 && dress < 8)
        {
            const AZ::Data::AssetId& material = m_sceneMaterials[dress - 4];
            if (material.IsValid())
            {
                AZ::Render::MaterialComponentRequestBus::Event(id, &AZ::Render::MaterialComponentRequests::SetMaterialAssetIdOnDefaultSlot, material);
            }
        }
        else if (dress >= 0 && dress < 3)
        {
            if (m_dressMaterials[dress].IsValid())
            {
                AZ::Render::MaterialComponentRequestBus::Event(id, &AZ::Render::MaterialComponentRequests::SetMaterialAssetIdOnDefaultSlot,
                    m_dressMaterials[dress]);
            }
        }
        else if (dress == 3)
        {
            AZ::Render::AreaLightRequestBus::Event(id, &AZ::Render::AreaLightRequests::SetColor, m_lightTint);
            float intensity = 0.0f;
            AZ::Render::AreaLightRequestBus::EventResult(intensity, id, &AZ::Render::AreaLightRequests::GetIntensity);
            AZ::Render::AreaLightRequestBus::Event(id, static_cast<void (AZ::Render::AreaLightRequests::*)(float)>(&AZ::Render::AreaLightRequests::SetIntensity),
                intensity * m_lightIntensityScale);

            if (m_lightRadiusScale > 1.01f)
            {
                float radius = 0.0f;
                AZ::Render::AreaLightRequestBus::EventResult(radius, id, &AZ::Render::AreaLightRequests::GetAttenuationRadius);
                AZ::Render::AreaLightRequestBus::Event(id, &AZ::Render::AreaLightRequests::SetAttenuationRadius, radius * m_lightRadiusScale);
            }
        }
    }

    void EndlessLevelComponent::PublishPlayerState()
    {
        auto* registry = AZ::SettingsRegistry::Get();
        if (!registry || !m_followEntity.IsValid())
        {
            return;
        }
        AZ::Vector3 at = AZ::Vector3::CreateZero();
        AZ::TransformBus::EventResult(at, m_followEntity, &AZ::TransformBus::Events::GetWorldTranslation);
        // How lit the player is: from the nearest light that's on (a flickering one counts half).
        const float reach = m_settings.m_cellSize * 1.25f + 1.0f;
        float light = 0.0f;
        for (const auto& [key, chunk] : m_chunks)
        {
            if (m_blackout)
            {
                break; // Level 1's Flickering: every hall light out
            }
            for (const AZ::Vector3& lamp : chunk.m_litLights)
            {
                const float dx = lamp.GetX() - at.GetX();
                const float dy = lamp.GetY() - at.GetY();
                const float d = std::sqrt(dx * dx + dy * dy);
                float lit = AZStd::clamp(1.0f - (d - 1.0f) / reach, 0.0f, 1.0f);
                if (lamp.GetZ() < 0.0f)
                {
                    lit *= 0.5f;
                }
                light = AZStd::max(light, lit);
            }
        }
        // The spawn room's own working ceiling lights (the forward base's room): they light you like any other.
        if (m_settings.m_style == 0 && m_settings.m_catalog < 0 && !m_mainMenu)
        {
            for (const auto& lamp : Base::Get().m_roomLights)
            {
                const float dx = lamp.first - at.GetX();
                const float dy = lamp.second - at.GetY();
                light = AZStd::max(light, AZStd::clamp(1.0f - (std::sqrt(dx * dx + dy * dy) - 1.0f) / reach, 0.0f, 1.0f));
            }
        }
        // The base's own lights that are on.
        if (m_buildEnabled)
        {
            for (const Base::Placed& p : Base::Get().m_placed)
            {
                const float r = Base::State::LightRadius(p.m_kind);
                if (r > 0.0f && (p.m_powered || Base::Info(p.m_kind).m_power <= 0.0f))
                {
                    const float dx = p.m_x - at.GetX();
                    const float dy = p.m_y - at.GetY();
                    light = AZStd::max(light, AZStd::clamp(1.0f - (std::sqrt(dx * dx + dy * dy) - 1.0f) / r, 0.0f, 1.0f));
                }
            }
        }
        registry->Set("/NoclipProtocol/Player/HasBase", Base::Get().m_beaconUp); // lets sanity recover past 80%
        // A burning flare (thrown, or from the flare gun) lights you too.
        double flareLight = 0.0;
        registry->Get(flareLight, "/NoclipProtocol/Player/FlareLight");
        light = AZStd::max(light, static_cast<float>(flareLight));
        if (IsOutdoors())
        {
            static const float daylight[3] = { 1.0f, 0.6f, 0.15f }; // day, dusk, night (the moon)
            light = AZStd::max(light, daylight[AZStd::clamp(Catalog::Levels[m_settings.m_catalog].m_outdoorMood, 0, 2)]);
        }
        registry->Set("/NoclipProtocol/Player/Light", static_cast<double>(light));
        UpdatePickups(at);
        // The forward base is the arrival room around the spawn point.
        const Level0::Point base = Level0::SpawnPoint(m_settings);
        const float bx = base.m_x - at.GetX();
        const float by = base.m_y - at.GetY();
        registry->Set("/NoclipProtocol/Hud/base.distance", static_cast<double>(std::sqrt(bx * bx + by * by)));
        registry->Set("/NoclipProtocol/Hud/base.x", static_cast<double>(base.m_x));
        registry->Set("/NoclipProtocol/Hud/base.y", static_cast<double>(base.m_y));
        static const char* const titles[] = { "LEVEL 0", "LEVEL 1", "LEVEL 2", "SITE-[REDACTED]" };
        static const char* const subtitles[] = { "THE LOBBY · UNSTABLE", "HABITABLE ZONE · DAMP", "PIPE DREAMS · HOT",
                                                 "SUBLEVEL 4 · BREACH 4-A" };
        if (m_settings.m_catalog >= 0)
        {
            const Catalog::Level& level = Catalog::Levels[m_settings.m_catalog];
            static const char* const moods[5] = { "BRIGHT", "QUIET", "DIM", "DARK", "NO LIGHT" };
            static const char* const danger[6] = { "", "CALM", "UNEASY", "HOSTILE", "DANGEROUS", "DEADLY" };
            AZStd::string name = level.m_name;
            for (char& ch : name) { ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch))); }
            registry->Set("/NoclipProtocol/Hud/level.title", AZStd::string::format("LEVEL %d", level.m_number));
            registry->Set("/NoclipProtocol/Hud/level.subtitle",
                AZStd::string::format("%s \xc2\xb7 %s", name.c_str(), level.m_danger >= 4 ? danger[level.m_danger] : moods[m_settings.m_light]));
            registry->Set("/NoclipProtocol/Hud/level.depth", static_cast<double>(level.m_number + 1));
        }
        else
        {
            const int style = AZStd::clamp(m_settings.m_style, 0, 3);
            registry->Set("/NoclipProtocol/Hud/level.title", AZStd::string(titles[style]));
            registry->Set("/NoclipProtocol/Hud/level.subtitle", AZStd::string(subtitles[style]));
        }

        if (m_settings.m_style == 3)
        {
            // The briefing terminal: "[E] Access" when standing at it. The HUD opens the terminal page on E.
            const float tx = Level0::Facility::TerminalX - at.GetX();
            const float ty = Level0::Facility::TerminalY - at.GetY();
            const bool near = tx * tx + ty * ty < 1.8f * 1.8f;
            if (near != m_terminalPrompt)
            {
                m_terminalPrompt = near;
                registry->Set("/NoclipProtocol/Hud/interact.verb", AZStd::string(near ? "Access" : ""));
                registry->Set("/NoclipProtocol/Hud/interact.item", AZStd::string(near ? "Secure terminal" : ""));
                registry->Set("/NoclipProtocol/Hud/interact.target", AZStd::string(near ? "terminal" : ""));
            }
            bool accepted = false;
            registry->Get(accepted, "/NoclipProtocol/Intro/Accepted");
            if (accepted && !m_accepted)
            {
                m_accepted = true;
                registry->Set("/NoclipProtocol/Hud/game.objective", AZStd::string("Enter Breach 4-A"));
                registry->Set("/NoclipProtocol/Hud/game.progress", AZStd::string("Breach chamber, end of the corridor"));
            }
        }
    }

    void EndlessLevelComponent::StartBuilding()
    {
        // The forward base: Level 0's spawn room (not the main menu's backdrop).
        m_buildEnabled = m_settings.m_style == 0 && m_settings.m_catalog < 0 && !m_mainMenu && m_settings.m_spawnRoomRadius > 0;
        Base::State& base = Base::Get();
        base.LoadOnce(); // the expedition's stockpile and base (CONTINUE), once per run
        base.m_requests.clear();
        base.m_pickRequested = false;
        base.m_useRequested = false;
        base.m_active = m_buildEnabled;
        m_built.clear();
        m_collected.clear();
        m_promptPickup = 0;
        m_pickupPrompt = false;
        m_useTarget = -1;
        auto load = [](const char* path, AZ::Data::Asset<AzFramework::Spawnable>& asset)
        {
            AZ::Data::AssetId id;
            AZ::Data::AssetCatalogRequestBus::BroadcastResult(id, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath, path,
                azrtti_typeid<AzFramework::Spawnable>(), false);
            if (id.IsValid())
            {
                asset = AZ::Data::AssetManager::Instance().GetAsset<AzFramework::Spawnable>(id, AZ::Data::AssetLoadBehavior::PreLoad);
                return true;
            }
            AZ_Warning("NoclipProtocol", false, "Base building: '%s' not found", path);
            return false;
        };
        // The ways on: an EXIT door, stairs down, a drop into water (Tools/Levels/make_exits.py).
        m_exiting = false;
        if (!m_mainMenu && m_settings.m_style != 3)
        {
            load("prefabs/levels/exit_door.spawnable", m_exitAssets[0]);
            load("prefabs/levels/exit_stairs.spawnable", m_exitAssets[1]);
            load("prefabs/levels/exit_water.spawnable", m_exitAssets[2]);
        }
        // The reality anchor in every spawn room (not the menu or the intro).
        m_anchorTicket = AzFramework::EntitySpawnTicket();
        m_anchorLightTicket = AzFramework::EntitySpawnTicket();
        if (!m_mainMenu && m_settings.m_style != 3 && m_settings.m_spawnRoomRadius > 0)
        {
            load("prefabs/base/piece_realityanchor.spawnable", m_anchorAsset);
            load("prefabs/base/build_uvlamp.spawnable", m_anchorLightAsset);
        }
        // Supplies' pieces (every level with supplies, not the menu or the intro).
        if (!m_mainMenu && m_settings.m_style <= 2)
        {
            static const char* const pickups[6] = { "prefabs/base/pickup_scrap.spawnable", "prefabs/base/pickup_wire.spawnable",
                                                    "prefabs/base/pickup_fuel.spawnable", "prefabs/base/pickup_water.spawnable",
                                                    "prefabs/base/pickup_document.spawnable", "prefabs/base/pickup_sample.spawnable" };
            for (int i = 0; i < 6; ++i)
            {
                load(pickups[i], m_pickupAssets[i]);
            }
        }
        if (!m_buildEnabled)
        {
            return;
        }
        // Put the saved base back up (the pieces spawn once their assets are in).
        base.m_beaconUp = false;
        for (const Base::Placed& piece : base.m_placed)
        {
            Base::Request restore{ true, piece.m_kind, piece.m_x, piece.m_y, piece.m_yaw };
            restore.m_restore = true;
            base.m_requests.push_back(restore);
        }
        base.m_placed.clear();
        const float r = static_cast<float>(m_settings.m_spawnRoomRadius);
        const float cell = m_settings.m_cellSize;
        base.m_minX = -r * cell;
        base.m_minY = -r * cell;
        base.m_maxX = (r + 1.0f) * cell;
        base.m_maxY = (r + 1.0f) * cell;
        base.m_cell = cell;
        base.m_breachX = Level0::Level0Breach::X;
        base.m_breachY = Level0::Level0Breach::Y;
        // The room's two doorways (Level0Layout: north wall, one cell in from each side).
        {
            const int door = AZStd::max(1, m_settings.m_spawnRoomRadius - 1);
            base.m_doorways[0] = Base::Doorway{ (static_cast<float>(-door) + 0.5f) * cell, base.m_maxY, "north-west doorway" };
            base.m_doorways[1] = Base::Doorway{ (static_cast<float>(door) + 0.5f) * cell, base.m_maxY, "north doorway" };
        }
        // The room's own ceiling lights that work (for "light inside" and dark corners).
        base.m_roomLights.clear();
        base.m_pillars.clear();
        {
            int cx0 = 0, cy0 = 0, cx1 = 0, cy1 = 0;
            Level0::WorldToChunk(m_settings, base.m_minX + 0.1f, base.m_minY + 0.1f, cx0, cy0);
            Level0::WorldToChunk(m_settings, base.m_maxX - 0.1f, base.m_maxY - 0.1f, cx1, cy1);
            for (int cx = cx0; cx <= cx1; ++cx)
            {
                for (int cy = cy0; cy <= cy1; ++cy)
                {
                    const Level0::ChunkLayout layout = Level0::GenerateChunk(m_settings, cx, cy);
                    for (const Level0::Box& pillar : layout.m_pillars)
                    {
                        if (pillar.m_cx > base.m_minX && pillar.m_cx < base.m_maxX && pillar.m_cy > base.m_minY && pillar.m_cy < base.m_maxY)
                        {
                            base.m_pillars.push_back({ pillar.m_cx, pillar.m_cy });
                        }
                    }
                    for (const Level0::Light& light : layout.m_lights)
                    {
                        const float x = light.m_position.m_x, y = light.m_position.m_y;
                        if (light.m_state != Level0::LightState::Dead && x > base.m_minX && x < base.m_maxX && y > base.m_minY && y < base.m_maxY)
                        {
                            base.m_roomLights.push_back({ x, y });
                        }
                    }
                }
            }
        }
        static const char* const paths[BuildPieceCount] = {
            "prefabs/base/build_pole.spawnable", "prefabs/base/build_floodlight.spawnable", "prefabs/base/build_flare.spawnable",
            "prefabs/base/build_beacon.spawnable", "prefabs/base/build_beaconlight.spawnable", "prefabs/base/build_uvlamp.spawnable",
        };
        for (int i = 0; i < BuildPieceCount; ++i)
        {
            load(paths[i], m_buildAssets[i]);
        }
        for (int k = 0; k < Base::KindCount; ++k)
        {
            if (const char* prefab = Base::Info(static_cast<Base::Kind>(k)).m_prefab)
            {
                load(prefab, m_kindAssets[k]);
            }
        }
        load("prefabs/base/piece_breachseam.spawnable", m_seamAsset);
        m_seamShown = -1.0f;
        m_crateUp = false;
    }

    void EndlessLevelComponent::SpawnPieceLight(int index)
    {
        Base::State& base = Base::Get();
        if (index < 0 || index >= static_cast<int>(base.m_placed.size()) || index >= static_cast<int>(m_built.size()))
        {
            return;
        }
        const Base::Placed& p = base.m_placed[index];
        const Base::ItemInfo& info = Base::Info(p.m_kind);
        BuiltPiece& built = m_built[index];
        auto spawn = [&](const AZ::Data::Asset<AzFramework::Spawnable>& asset, float z, float yaw)
        {
            if (!asset.IsReady())
            {
                return;
            }
            built.m_light.emplace_back(asset);
            SpawnBox(built.m_light.back(), Level0::Box{ p.m_x, p.m_y, z, 1.0f, 1.0f, 1.0f }, false, yaw);
        };
        switch (p.m_kind)
        {
        case Base::Kind::Floodlight: spawn(m_buildAssets[BuildFloodlight], 2.3f, p.m_yaw); break;
        case Base::Kind::CeilingPanel: spawn(m_pieceAssets[PieceLight], m_settings.m_ceilingHeight, p.m_yaw); break;
        case Base::Kind::FlareStand: spawn(m_buildAssets[BuildFlare], 0.78f, p.m_yaw); break;
        case Base::Kind::Beacon: spawn(m_buildAssets[BuildBeaconLight], 1.6f, p.m_yaw); break;
        case Base::Kind::UvLamp: spawn(m_buildAssets[BuildUvLamp], 1.3f, p.m_yaw); break;
        default:
            switch (info.m_light)
            {
            case Base::Light::Warm: spawn(m_buildAssets[BuildFloodlight], info.m_lightZ, p.m_yaw); break;
            case Base::Light::Uv: spawn(m_buildAssets[BuildUvLamp], info.m_lightZ, p.m_yaw + 1.5707963f); break;
            case Base::Light::Red: spawn(m_buildAssets[BuildFlare], info.m_lightZ, p.m_yaw); break;
            case Base::Light::Gold: spawn(m_buildAssets[BuildBeaconLight], info.m_lightZ, p.m_yaw); break;
            default: break;
            }
            break;
        }
        built.m_lightOn = true;
    }

    void EndlessLevelComponent::DoBuildRequests()
    {
        Base::State& base = Base::Get();
        if (!m_buildEnabled || base.m_requests.empty())
        {
            return;
        }
        for (const auto& asset : m_buildAssets)
        {
            if (asset.GetId().IsValid() && !asset.IsReady())
            {
                return; // still loading: keep the requests for the next tick
            }
        }
        for (const auto& asset : m_kindAssets)
        {
            if (asset.GetId().IsValid() && !asset.IsReady())
            {
                return;
            }
        }
        auto* registry = AZ::SettingsRegistry::Get();
        auto toast = [registry](const char* text)
        {
            if (registry)
            {
                double now = 0.0;
                registry->Get(now, "/NoclipProtocol/Hud/time");
                registry->Set("/NoclipProtocol/Hud/toast", AZStd::string(text));
                registry->Set("/NoclipProtocol/Hud/toast.until", now + 3.0);
            }
        };
        auto despawn = [](AZStd::vector<AzFramework::EntitySpawnTicket>& tickets)
        {
            if (auto* spawner = AzFramework::SpawnableEntitiesInterface::Get())
            {
                for (auto& ticket : tickets)
                {
                    if (ticket.IsValid())
                    {
                        spawner->DespawnAllEntities(ticket);
                    }
                }
            }
            tickets.clear();
        };
        const AZStd::vector<Base::Request> requests = AZStd::move(base.m_requests);
        base.m_requests.clear();
        for (const Base::Request& request : requests)
        {
            if (!request.m_place)
            {
                // Demolish: the piece whose footprint is aimed at (or the nearest within 1.5 m); half of what it cost comes back.
                int best = -1;
                float bestD = 1.5f * 1.5f;
                for (int i = 0; i < static_cast<int>(base.m_placed.size()); ++i)
                {
                    const Base::Placed& p = base.m_placed[i];
                    const Base::ItemInfo& pi = Base::Info(p.m_kind);
                    const float dx = p.m_x - request.m_x;
                    const float dy = p.m_y - request.m_y;
                    const float reach = 0.5f * AZStd::max(pi.m_sizeX, pi.m_sizeY);
                    const float d = AZStd::max(0.0f, std::sqrt(dx * dx + dy * dy) - reach);
                    if (d * d < bestD)
                    {
                        bestD = d * d;
                        best = i;
                    }
                }
                if (best < 0)
                {
                    continue;
                }
                despawn(m_built[best].m_body);
                despawn(m_built[best].m_light);
                const Base::ItemInfo& info = Base::Info(base.m_placed[best].m_kind);
                base.m_scrap += info.m_scrap / 2;
                base.m_wire += info.m_wire / 2;
                base.m_fuel += info.m_fuel / 2;
                if (base.m_placed[best].m_kind == Base::Kind::Beacon)
                {
                    base.m_beaconUp = base.Count(Base::Kind::Beacon) > 1;
                }
                base.m_placed.erase(base.m_placed.begin() + best);
                m_built.erase(m_built.begin() + best);
                base.Save();
                continue;
            }
            const Base::ItemInfo& info = Base::Info(request.m_kind);
            if (info.m_project)
            {
                continue;
            }
            if (!request.m_restore && base.Blocked(request.m_kind, request.m_x, request.m_y, request.m_yaw))
            {
                continue; // the HUD checks first; things may have changed since
            }
            BuiltPiece built;
            auto spawn = [&](BuildPiece piece, const Level0::Box& box, bool stretch)
            {
                if (!m_buildAssets[piece].IsReady())
                {
                    return;
                }
                built.m_body.emplace_back(m_buildAssets[piece]);
                SpawnBox(built.m_body.back(), box, stretch, request.m_yaw);
            };
            const float x = request.m_x;
            const float y = request.m_y;
            switch (request.m_kind)
            {
            case Base::Kind::Floodlight: spawn(BuildPole, Level0::Box{ x, y, 1.1f, 0.12f, 0.12f, 2.2f }, true); break;
            case Base::Kind::CeilingPanel: break; // all light
            case Base::Kind::FlareStand: spawn(BuildPole, Level0::Box{ x, y, 0.35f, 0.1f, 0.1f, 0.7f }, true); break;
            case Base::Kind::Beacon: spawn(BuildBeacon, Level0::Box{ x, y, 0.7f, 0.4f, 0.4f, 1.4f }, true); break;
            case Base::Kind::UvLamp: spawn(BuildPole, Level0::Box{ x, y, 0.6f, 0.1f, 0.1f, 1.2f }, true); break;
            default:
            {
                const auto& asset = m_kindAssets[static_cast<int>(request.m_kind)];
                if (asset.IsReady())
                {
                    built.m_body.emplace_back(asset);
                    SpawnBox(built.m_body.back(), Level0::Box{ x, y, 0.0f, 1.0f, 1.0f, 1.0f }, false, request.m_yaw);
                }
                break;
            }
            }
            const bool lightOnly = request.m_kind == Base::Kind::CeilingPanel;
            if (built.m_body.empty() && !lightOnly)
            {
                continue;
            }
            if (!request.m_restore)
            {
                base.m_scrap -= info.m_scrap;
                base.m_wire -= info.m_wire;
                base.m_fuel -= info.m_fuel;
            }
            base.m_placed.push_back(Base::Placed{ request.m_kind, x, y, request.m_yaw });
            m_built.push_back(AZStd::move(built));
            SpawnPieceLight(static_cast<int>(m_built.size()) - 1);
            if (!request.m_restore)
            {
                base.Save();
            }
            if (request.m_kind == Base::Kind::Beacon && !base.m_beaconUp)
            {
                base.m_beaconUp = true;
                if (!request.m_restore)
                {
                    toast("FOUNDATION BEACON ONLINE \xc2\xb7 FORWARD BASE ESTABLISHED");
                }
                if (registry)
                {
                    registry->Set("/NoclipProtocol/Hud/game.objective", AZStd::string("Forward base established"));
                    registry->Set("/NoclipProtocol/Hud/game.progress", AZStd::string("Scout Level 0 and find a way deeper"));
                }
            }
        }
    }

    void EndlessLevelComponent::UpdateBase(float deltaTime, const AZ::Vector3& at)
    {
        Base::State& base = Base::Get();
        auto* registry = AZ::SettingsRegistry::Get();
        const bool inBase = m_buildEnabled && at.GetX() > base.m_minX && at.GetX() < base.m_maxX && at.GetY() > base.m_minY && at.GetY() < base.m_maxY;
        base.Simulate(AZStd::min(deltaTime, 0.25f), inBase);
        if (!base.m_toast.empty() && registry)
        {
            double now = 0.0;
            registry->Get(now, "/NoclipProtocol/Hud/time");
            registry->Set("/NoclipProtocol/Hud/toast", base.m_toast);
            registry->Set("/NoclipProtocol/Hud/toast.until", now + 3.5);
            base.m_toast.clear();
        }
        if (!m_buildEnabled)
        {
            return;
        }
        // A comfortable base steadies you: a little sanity back each second you spend in it.
        if (inBase && registry && base.m_comfort > 0)
        {
            double add = 0.0;
            registry->Get(add, "/NoclipProtocol/Player/SanityAdd");
            registry->Set("/NoclipProtocol/Player/SanityAdd", add + base.m_comfort * 0.0004 * deltaTime);
        }
        auto* spawner = AzFramework::SpawnableEntitiesInterface::Get();
        // Lights follow the power (a blackout, the breaker, a piece out of the cables' reach).
        for (int i = 0; i < static_cast<int>(base.m_placed.size()) && i < static_cast<int>(m_built.size()); ++i)
        {
            const bool want = base.m_placed[i].m_powered;
            if (want == m_built[i].m_lightOn)
            {
                continue;
            }
            if (want)
            {
                SpawnPieceLight(i);
            }
            else
            {
                if (spawner)
                {
                    for (auto& ticket : m_built[i].m_light)
                    {
                        if (ticket.IsValid())
                        {
                            spawner->DespawnAllEntities(ticket);
                        }
                    }
                }
                m_built[i].m_light.clear();
                m_built[i].m_lightOn = false;
            }
        }
        // Breach 4-A: sealed, a glowing seam down the middle; a delivery opens it a crack.
        const auto& tear = m_seamAsset;
        const float width = 0.04f + 0.86f * AZStd::clamp(base.m_breachOpen, 0.0f, 1.0f);
        if (tear.IsReady() && !m_seamTicket.IsValid())
        {
            m_seamTicket = AzFramework::EntitySpawnTicket(tear);
            m_seamEntities.clear();
            AzFramework::SpawnAllEntitiesOptionalArgs args;
            const AZ::Vector3 place(base.m_breachX, base.m_breachY - 0.26f, 1.35f);
            const AZ::Vector3 scale(width, 0.06f, 2.6f);
            args.m_preInsertionCallback = [place, scale](AzFramework::EntitySpawnTicket::Id, AzFramework::SpawnableEntityContainerView view)
            {
                if (view.empty())
                {
                    return;
                }
                if (auto* transform = (*view.begin())->FindComponent<AzFramework::TransformComponent>())
                {
                    AzFramework::TransformComponentConfiguration config;
                    config.m_localTransform = AZ::Transform::CreateTranslation(place);
                    config.m_worldTransform = config.m_localTransform;
                    transform->SetConfiguration(config);
                }
                for (AZ::Entity* entity : view)
                {
                    if (auto* nonUniformScale = entity->FindComponent<AzFramework::NonUniformScaleComponent>())
                    {
                        nonUniformScale->SetScale(scale);
                    }
                }
            };
            args.m_completionCallback = [this](AzFramework::EntitySpawnTicket::Id, AzFramework::SpawnableConstEntityContainerView view)
            {
                for (const AZ::Entity* entity : view)
                {
                    m_seamEntities.push_back(entity->GetId());
                }
            };
            if (spawner)
            {
                spawner->SpawnAllEntities(m_seamTicket, AZStd::move(args));
            }
            m_seamShown = width;
        }
        else if (std::fabs(width - m_seamShown) > 0.005f && !m_seamEntities.empty())
        {
            for (const AZ::EntityId& id : m_seamEntities)
            {
                AZ::NonUniformScaleRequestBus::Event(id, &AZ::NonUniformScaleRequests::SetScale, AZ::Vector3(width, 0.06f, 2.6f));
            }
            m_seamShown = width;
        }
        // A delivered Foundation crate waits in front of the breach until it's opened.
        const auto& crate = m_kindAssets[static_cast<int>(Base::Kind::SupplyCrate)];
        const bool wantCrate = !base.m_waiting.empty() && (base.m_breachOpen > 0.5f || base.m_breachTimer <= 0.0f);
        if (wantCrate && !m_crateUp && crate.IsReady())
        {
            m_crateTicket = AzFramework::EntitySpawnTicket(crate);
            SpawnBox(m_crateTicket, Level0::Box{ base.m_breachX + 0.4f, base.m_breachY + 1.5f, 0.0f, 1.0f, 1.0f, 1.0f }, false, 0.2f);
            m_crateUp = true;
        }
        else if (base.m_waiting.empty() && m_crateUp)
        {
            if (spawner && m_crateTicket.IsValid())
            {
                spawner->DespawnAllEntities(m_crateTicket);
            }
            m_crateTicket = AzFramework::EntitySpawnTicket();
            m_crateUp = false;
        }
    }

    void EndlessLevelComponent::CheckNoclipSpots()
    {
        if (m_noclipping || !m_followEntity.IsValid())
        {
            return;
        }
        AZ::Vector3 at = AZ::Vector3::CreateZero();
        AZ::TransformBus::EventResult(at, m_followEntity, &AZ::TransformBus::Events::GetWorldTranslation);
        for (const auto& [key, chunk] : m_chunks)
        {
            for (const AZ::Vector3& spot : chunk.m_noclipSpots)
            {
                const AZ::Vector3 d = at - spot;
                const bool breach = m_settings.m_style == 3;
                const bool inside = breach
                    ? std::fabs(d.GetX()) < 1.5f && std::fabs(d.GetY()) < 0.35f // walking through the 3 m wide hole
                    : d.GetX() * d.GetX() + d.GetY() * d.GetY() <= 0.6f * 0.6f;
                if (!inside || std::fabs(d.GetZ()) > 2.5f) // the followed entity may be the eye (1.6 m up), not the feet
                {
                    continue;
                }
                auto* registry = AZ::SettingsRegistry::Get();
                double now = 0.0;
                if (registry)
                {
                    registry->Get(now, "/NoclipProtocol/Hud/time");
                }
                if (breach && !m_accepted)
                {
                    // Sealed until the briefing is accepted at the terminal.
                    if (registry && now - m_sealedToastAt > 4.0)
                    {
                        m_sealedToastAt = static_cast<float>(now);
                        registry->Set("/NoclipProtocol/Hud/toast", AZStd::string("BREACH 4-A SEALED · ACCEPT THE BRIEFING FIRST"));
                        registry->Set("/NoclipProtocol/Hud/toast.until", now + 3.0);
                    }
                    return;
                }
                m_noclipping = true;
                static const char* const next[] = { "Level1", "Level2", "Backrooms", "Level0" };
                AZStd::string target = !m_noclipTarget.empty() ? m_noclipTarget : AZStd::string(next[AZStd::clamp(m_settings.m_style, 0, 3)]);
                if (m_settings.m_catalog >= 0 || (m_noclipTarget.empty() && m_settings.m_style == 2))
                {
                    // Deeper: one to four levels on, picked by the tear's place (the same tear always leads to the same
                    // level). The hubs (The Matrix, The Hub) lead anywhere; The Exit? leads back to the Lobby.
                    const int from = m_settings.m_catalog >= 0 ? m_settings.m_catalog : 2;
                    const AZ::u64 h = m_settings.m_seed ^ (static_cast<AZ::u64>(static_cast<AZ::s64>(spot.GetX() * 7.0f)) * 0x9E3779B97F4A7C15ull)
                                    ^ (static_cast<AZ::u64>(static_cast<AZ::s64>(spot.GetY() * 7.0f)) * 0xC2B2AE3D27D4EB4Full);
                    const int mixed = static_cast<int>((h ^ (h >> 29)) % 1000003ull);
                    int to = from + 1 + mixed % 4;
                    if (from == 12 || from == 52)
                    {
                        to = 3 + mixed % (Catalog::LevelCount - 3);
                    }
                    if (from == Catalog::LevelCount - 1 || to >= Catalog::LevelCount)
                    {
                        to = from == Catalog::LevelCount - 1 ? 0 : Catalog::LevelCount - 1;
                    }
                    if (registry)
                    {
                        registry->Set("/NoclipProtocol/Level/Number", static_cast<AZ::s64>(to));
                    }
                    target = LevelFileFor(to);
                }
                AZ_Printf("NoclipProtocol", "Noclip spot at %.1f %.1f: falling through into %s", spot.GetX(), spot.GetY(), target.c_str());
                if (registry)
                {
                    registry->Set("/NoclipProtocol/Hud/toast", AZStd::string(breach ? "Stepping through Breach 4-A..." : "You slip through the floor..."));
                    registry->Set("/NoclipProtocol/Hud/toast.until", now + 3.0);
                    registry->Set("/NoclipProtocol/Level/Arrived", AZStd::string(breach ? "breach" : "noclip"));
                }
                // Next frame, outside this tick: loading a level tears down this component.
                AZ::TickBus::QueueFunction([target]()
                {
                    if (auto* console = AZ::Interface<AZ::IConsole>::Get())
                    {
                        console->PerformCommand(AZStd::string::format("LoadLevel %s", target.c_str()).c_str());
                    }
                });
                return;
            }
        }
    }

    void EndlessLevelComponent::CheckExits()
    {
        if (m_noclipping || m_exiting || !m_followEntity.IsValid() || m_mainMenu)
        {
            return;
        }
        AZ::Vector3 at = AZ::Vector3::CreateZero();
        AZ::TransformBus::EventResult(at, m_followEntity, &AZ::TransformBus::Events::GetWorldTranslation);
        for (const auto& [key, chunk] : m_chunks)
        {
            for (const Level0::ChunkLayout::Exit& exit : chunk.m_exits)
            {
                const float dx = at.GetX() - exit.m_at.m_x, dy = at.GetY() - exit.m_at.m_y;
                bool through = false;
                if (exit.m_kind == 0)
                {
                    // Walking into the doorway: close to the door's face, between its jambs.
                    const float fx = -std::sin(exit.m_yaw), fy = std::cos(exit.m_yaw);
                    const float ahead = dx * fx + dy * fy, across = dx * fy - dy * fx;
                    through = ahead < 0.45f && ahead > -0.3f && std::fabs(across) < 0.5f && std::fabs(at.GetZ()) < 2.5f;
                }
                else if (exit.m_kind == 6)
                {
                    // Level 47's hollow trees: stepped into.
                    through = dx * dx + dy * dy < 0.6f * 0.6f && std::fabs(at.GetZ()) < 2.5f;
                }
                else if (exit.m_kind == 5)
                {
                    // Level 40's revolving door (its model is the layout's): walked round into its drum.
                    through = dx * dx + dy * dy < 0.7f * 0.7f && std::fabs(at.GetZ()) < 2.5f;
                }
                else if (exit.m_kind == 7 || exit.m_kind == 8)
                {
                    // Level 0's flickering wall (thrown through) and its holes (stepped into): inside the box
                    through = std::fabs(dx) < exit.m_halfX && std::fabs(dy) < exit.m_halfY && std::fabs(at.GetZ()) < 2.5f;
                }
                else if (exit.m_kind == 4)
                {
                    // A drain at a deep pool's bottom: swum down to it.
                    through = std::fabs(dx) < exit.m_halfX && std::fabs(dy) < exit.m_halfY && at.GetZ() < exit.m_at.m_z + 1.0f;
                }
                else
                {
                    // Down the stairs / into the water: inside the hole and below the floor.
                    through = std::fabs(dx) < exit.m_halfX && std::fabs(dy) < exit.m_halfY &&
                              at.GetZ() < (exit.m_kind == 1 ? -0.7f : (exit.m_kind == 3 ? -12.0f : -0.4f));
                }
                if (!through)
                {
                    continue;
                }
                m_exiting = true;
                // Where it goes. A door: the next level. Stairs: the next stairwell level on (or deeper). Water: a
                // water level (The Poolrooms first). From Levels 0-2, their own next levels for a door.
                const int from = m_settings.m_catalog >= 0 ? m_settings.m_catalog : AZStd::clamp(m_settings.m_style, 0, 2);
                auto nextWith = [from](int layout, int fallback)
                {
                    for (int step = 1; step < Catalog::LevelCount; ++step)
                    {
                        const int n = (from + step) % Catalog::LevelCount;
                        if (n > 2 && Catalog::Levels[n].m_layout == layout)
                        {
                            return n;
                        }
                    }
                    return fallback;
                };
                int to = exit.m_kind == 7 ? 1 // Level 0's flickering wall: Level 1
                       : exit.m_kind == 8 ? 3 + static_cast<int>(std::fabs(exit.m_at.m_x * 3.0f + exit.m_at.m_y * 11.0f)) % 97 // a hole: nobody knows where
                       : exit.m_kind == 6 ? 3 + static_cast<int>(std::fabs(exit.m_at.m_x * 7.0f + exit.m_at.m_y * 13.0f)) % 96 // no-clipped: somewhere else
                       : exit.m_kind == 5 ? 9 + static_cast<int>(std::fabs(std::floor(exit.m_at.m_x / 48.0f) + std::floor(exit.m_at.m_y / 48.0f))) % 3 // Level 40's revolving door: Level 9, 10 or 11
                       : exit.m_kind == 3 ? (from * 7 + 13) % 100 // fallen off the world: somewhere else
                       : exit.m_kind == 0 ? (HabitableZone() ? 22
                         : (m_settings.m_style == 2 && m_settings.m_catalog < 0) ? [&]()
                           {
                               // Level 2's doors (the wiki): mostly to Levels 1, 3 and 4; now and then a plywood door (31), a
                               // furnished-house room (64), an oversized door engraved "70"
                               const uint32_t h = static_cast<uint32_t>(static_cast<int>(std::floor(exit.m_at.m_x)) * 73856093) ^ static_cast<uint32_t>(static_cast<int>(std::floor(exit.m_at.m_y)) * 19349663);
                               const uint32_t r = (h >> 5) % 100;
                               return r < 28 ? 1 : r < 58 ? 3 : r < 85 ? 4 : r < 90 ? 31 : r < 95 ? 64 : 70;
                           }() : m_settings.m_scene == 39 ? 4 : m_settings.m_scene == 41 ? 10 : m_settings.m_scene == 42 ? (static_cast<int>(std::fabs(std::floor(exit.m_at.m_x / 40.0f) + std::floor(exit.m_at.m_y / 40.0f))) % 3 == 0 ? 14 : static_cast<int>(std::fabs(std::floor(exit.m_at.m_x / 40.0f) + std::floor(exit.m_at.m_y / 40.0f))) % 3 == 1 ? 50 : 65) : (m_settings.m_scene == 33 || m_settings.m_scene == 38) ? 0 : m_settings.m_scene == 37 ? (static_cast<int>(std::fabs(std::floor(exit.m_at.m_x / 32.0f))) % 2 ? 11 : 9) : AZStd::min(from + 1, Catalog::LevelCount - 1)) // Level 40's employee door: Level 0
                       : exit.m_kind == 1 ? nextWith(6, AZStd::min(from + 2, Catalog::LevelCount - 1))
                                          : (from < 37 ? 37 : nextWith(5, 37));
                if (from == Catalog::LevelCount - 1 && exit.m_kind == 0)
                {
                    to = 0;
                }
                const AZStd::string target = LevelFileFor(to);
                auto* registry = AZ::SettingsRegistry::Get();
                double now = 0.0;
                if (registry)
                {
                    registry->Get(now, "/NoclipProtocol/Hud/time");
                    if (to > 2)
                    {
                        registry->Set("/NoclipProtocol/Level/Number", static_cast<AZ::s64>(to));
                    }
                    static const char* const toasts[3] = { "You step through the door...", "The stairs go down further than they should...",
                                                           "You drop into the water..." };
                    registry->Set("/NoclipProtocol/Hud/toast", AZStd::string(exit.m_kind == 7 ? "You throw yourself through the flickering wall..." : exit.m_kind == 8 ? "You fall into the dark, and keep falling..." : exit.m_kind == 6 ? "You step into the hollow, and through..." : exit.m_kind == 5 ? "The revolving door turns, and turns..." : toasts[AZStd::clamp(exit.m_kind, 0, 2)]));
                    registry->Set("/NoclipProtocol/Hud/toast.until", now + 3.0);
                    registry->Set("/NoclipProtocol/Level/Arrived", AZStd::string("noclip"));
                }
                AZ_Printf("NoclipProtocol", "Exit (%s) at %.1f %.1f: into level %d (%s)", exit.m_kind == 0 ? "door" : exit.m_kind == 1 ? "stairs" : exit.m_kind == 7 ? "flickering wall" : exit.m_kind == 8 ? "hole" : "water",
                          exit.m_at.m_x, exit.m_at.m_y, to, target.c_str());
                AZ::TickBus::QueueFunction([target]()
                {
                    if (auto* console = AZ::Interface<AZ::IConsole>::Get())
                    {
                        console->PerformCommand(AZStd::string::format("LoadLevel %s", target.c_str()).c_str());
                    }
                });
                return;
            }
        }
    }

    bool EndlessLevelComponent::HabitableZone() const
    {
        return m_settings.m_style == 1 && m_settings.m_scene == 0 && m_settings.m_catalog < 0 && !m_mainMenu;
    }

    // Level 1's Flickering (the wiki): now and then, with no warning but a brief flicker, every light in the halls goes
    // out for a while, and the entities hunt (MonsterSpawner: three times as often, and the Arms come out). And the smooth
    // way on: walk far enough and the pipes and dials take over, into Level 2.
    void EndlessLevelComponent::UpdateHabitableZone(float deltaTime)
    {
        auto* registry = AZ::SettingsRegistry::Get();
        if (!HabitableZone())
        {
            if (m_blackout && registry)
            {
                registry->Set("/NoclipProtocol/Level/Blackout", false);
            }
            m_blackout = false;
            m_hallLights.clear();
            return;
        }
        // The fog with them: a lit haze far off would give the dark away.
        auto fog = [&](bool dark)
        {
            AZ::EntityId environment;
            AZ::ComponentApplicationBus::Broadcast(&AZ::ComponentApplicationRequests::EnumerateEntities, [&](AZ::Entity* entity)
            {
                if (entity->GetState() == AZ::Entity::State::Active && entity->GetName() == "Atom Default Environment") { environment = entity->GetId(); }
            });
            if (!environment.IsValid())
            {
                return;
            }
            if (dark)
            {
                AZ::Render::DeferredFogRequestsBus::EventResult(m_blackoutFog, environment, &AZ::Render::DeferredFogRequests::GetFogColor);
            }
            AZ::Render::DeferredFogRequestsBus::Event(environment, &AZ::Render::DeferredFogRequests::SetFogColor,
                dark ? AZ::Vector3(0.004f, 0.004f, 0.004f) : m_blackoutFog);
        };
        auto setAll = [&](float scale)
        {
            for (const auto& [id, intensity] : m_hallLights)
            {
                AZ::Render::AreaLightRequestBus::Event(id, static_cast<void (AZ::Render::AreaLightRequests::*)(float)>(&AZ::Render::AreaLightRequests::SetIntensity),
                    intensity * scale);
                // the glowing fixture with it (dark: not drawn; it can't be seen in the dark anyway)
                AZ::Render::MeshComponentRequestBus::Event(id, &AZ::Render::MeshComponentRequests::SetVisibility, scale > 0.5f);
            }
        };
        if (m_blackoutNext <= 0.0f && !m_blackout && m_blackoutWarn <= 0.0f)
        {
            m_blackoutNext = 180.0f + static_cast<float>(std::rand() % 240); // the first one a few minutes in
        }
        if (s_blackoutNow && !m_blackout && m_blackoutWarn <= 0.0f)
        {
            s_blackoutNow = false;
            m_blackoutWarn = 2.4f;
        }
        if (m_blackout)
        {
            m_blackoutLeft -= deltaTime;
            if (m_blackoutLeft <= 0.0f)
            {
                m_blackout = false;
                setAll(1.0f);
                fog(false);
                m_blackoutNext = 180.0f + static_cast<float>(std::rand() % 300);
                if (registry) { registry->Set("/NoclipProtocol/Level/Blackout", false); }
            }
        }
        else if (m_blackoutWarn > 0.0f)
        {
            // the brief flicker first: on, off, on, off
            m_blackoutWarn -= deltaTime;
            setAll(std::fmod(m_blackoutWarn, 0.3f) < 0.15f ? 0.15f : 1.0f);
            if (m_blackoutWarn <= 0.0f)
            {
                m_blackout = true;
                m_blackoutLeft = 15.0f + static_cast<float>(std::rand() % 45);
                setAll(0.0f);
                fog(true);
                if (registry) { registry->Set("/NoclipProtocol/Level/Blackout", true); }
                AZ_Printf("NoclipProtocol", "Level 1: Flickering, the lights out for %.0f s (%d lights)", m_blackoutLeft, static_cast<int>(m_hallLights.size()));
            }
        }
        else
        {
            m_blackoutNext -= deltaTime;
            if (m_blackoutNext <= 0.0f)
            {
                m_blackoutWarn = 2.4f;
            }
        }
        // Lights of chunks since unloaded: dropped now and then (the ones whose entity is gone).
        m_hallPrune -= deltaTime;
        if (m_hallPrune <= 0.0f)
        {
            m_hallPrune = 5.0f;
            m_hallLights.erase(AZStd::remove_if(m_hallLights.begin(), m_hallLights.end(), [](const AZStd::pair<AZ::EntityId, float>& l)
            {
                // a live entity answers on its transform; a despawned one leaves the sentinel as it was
                AZ::Vector3 at(-1.0e9f, -1.0e9f, -1.0e9f);
                AZ::TransformBus::EventResult(at, l.first, &AZ::TransformBus::Events::GetWorldTranslation);
                return at.GetX() < -1.0e8f;
            }), m_hallLights.end());
        }
        // Far enough out, the way into Level 2 (Abandoned Utility Halls).
        if (m_followEntity.IsValid() && !m_leavingZone)
        {
            AZ::Vector3 me = AZ::Vector3::CreateZero();
            AZ::TransformBus::EventResult(me, m_followEntity, &AZ::TransformBus::Events::GetWorldTranslation);
            if (std::hypot(me.GetX(), me.GetY()) > 1200.0f)
            {
                m_leavingZone = true;
                const AZStd::string target = LevelFileFor(2);
                if (registry)
                {
                    double now = 0.0;
                    registry->Get(now, "/NoclipProtocol/Hud/time");
                    registry->Set("/NoclipProtocol/Hud/toast", AZStd::string("The concrete gives way to pipes and dials..."));
                    registry->Set("/NoclipProtocol/Hud/toast.until", now + 3.0);
                    registry->Set("/NoclipProtocol/Level/Arrived", AZStd::string("walked"));
                    registry->Set("/NoclipProtocol/Level/Blackout", false);
                }
                AZ_Printf("NoclipProtocol", "Level 1: walked far enough (%.0f m), into Level 2", std::hypot(me.GetX(), me.GetY()));
                AZ::TickBus::QueueFunction([target]()
                {
                    if (auto* console = AZ::Interface<AZ::IConsole>::Get())
                    {
                        console->PerformCommand(AZStd::string::format("LoadLevel %s", target.c_str()).c_str());
                    }
                });
            }
        }
    }

    // Level 0, the wiki's "Threshold": the hum's volume swings, and now and then spikes painfully loud (it hurts your
    // ears: a little damage, a little sanity); and the Red Rooms close on themselves: once you've been well inside one
    // a while, walking out of it brings you back in on its far side.
    void EndlessLevelComponent::UpdateThreshold(float deltaTime)
    {
        if (m_settings.m_style != 0 || m_settings.m_catalog >= 0 || m_mainMenu)
        {
            m_humEntities.clear();
            return;
        }
        auto* registry = AZ::SettingsRegistry::Get();
        // the hum
        if (m_humEntities.size() > 400)
        {
            m_humEntities.erase(m_humEntities.begin(), m_humEntities.begin() + 200);
        }
        if (m_spikeLeft > 0.0f)
        {
            m_spikeLeft -= deltaTime;
            if (m_spikeLeft <= 0.0f)
            {
                for (const AZ::EntityId& id : m_humEntities)
                {
                    MiniAudio::MiniAudioPlaybackRequestBus::Event(id, &MiniAudio::MiniAudioPlaybackRequests::SetVolumeDecibels, m_humDb);
                }
                m_spikeNext = 45.0f + static_cast<float>(std::rand() % 110);
            }
        }
        else
        {
            if (m_spikeNext <= 0.0f)
            {
                m_spikeNext = 45.0f + static_cast<float>(std::rand() % 110);
            }
            m_spikeNext -= deltaTime;
            if (m_spikeNext <= 0.0f && !m_humEntities.empty())
            {
                m_spikeLeft = 1.2f + static_cast<float>(std::rand() % 14) * 0.1f;
                MiniAudio::MiniAudioPlaybackRequestBus::EventResult(m_humDb, m_humEntities.back(), &MiniAudio::MiniAudioPlaybackRequests::GetVolumeDecibels);
                for (const AZ::EntityId& id : m_humEntities)
                {
                    MiniAudio::MiniAudioPlaybackRequestBus::Event(id, &MiniAudio::MiniAudioPlaybackRequests::SetVolumeDecibels, m_humDb + 14.0f);
                }
                if (registry)
                {
                    double damage = 0.0, sanity = 0.0;
                    registry->Get(damage, "/NoclipProtocol/Player/Damage");
                    registry->Set("/NoclipProtocol/Player/Damage", damage + 4.0);
                    registry->Get(sanity, "/NoclipProtocol/Player/SanityAdd");
                    registry->Set("/NoclipProtocol/Player/SanityAdd", sanity - 0.01);
                }
                AZ_Printf("NoclipProtocol", "Level 0: the hum spikes (%.1f s)", m_spikeLeft);
            }
        }
        // the Red Rooms
        if (!m_followEntity.IsValid())
        {
            return;
        }
        AZ::Vector3 me = AZ::Vector3::CreateZero();
        AZ::TransformBus::EventResult(me, m_followEntity, &AZ::TransformBus::Events::GetWorldTranslation);
        UpdateDarkFigure(deltaTime, me);
        if (s_zoneGo > 0)
        {
            const int want = s_zoneGo;
            s_zoneGo = 0;
            int pcx = 0, pcy = 0;
            Level0::WorldToChunk(m_settings, me.GetX(), me.GetY(), pcx, pcy);
            const float size = m_settings.m_cellSize * static_cast<float>(m_settings.m_chunkCells);
            for (int r = 1; r < 60; ++r)
            {
                bool found = false;
                for (int dx = -r; dx <= r && !found; ++dx)
                {
                    for (int dy = -r; dy <= r && !found; ++dy)
                    {
                        if (std::max(std::abs(dx), std::abs(dy)) != r || Level0::Level0Zone(m_settings, pcx + dx, pcy + dy) != want)
                        {
                            continue;
                        }
                        found = true;
                        const AZ::Vector3 to(static_cast<float>(pcx + dx) * size + m_settings.m_cellSize * 0.5f,
                                             static_cast<float>(pcy + dy) * size + m_settings.m_cellSize * 0.5f, me.GetZ()); // its corner cell: never a hole
                        AZ::Entity* entity = nullptr;
                        AZ::ComponentApplicationBus::BroadcastResult(entity, &AZ::ComponentApplicationRequests::FindEntity, m_followEntity);
                        if (auto* player = entity ? entity->FindComponent<FirstPersonControllerComponent>() : nullptr)
                        {
                            player->Teleport(to, 0.0f, 0.0f, false, false);
                        }
                        AZ_Printf("NoclipProtocol", "level0_zone %d: chunk %d %d (%.0f %.0f)", want, pcx + dx, pcy + dy, to.GetX(), to.GetY());
                    }
                }
                if (found)
                {
                    break;
                }
            }
            return;
        }
        int cx = 0, cy = 0;
        Level0::WorldToChunk(m_settings, me.GetX(), me.GetY(), cx, cy);
        const bool red = Level0::Level0Zone(m_settings, cx, cy) == 5;
        m_redTime = red ? m_redTime + deltaTime : 0.0f;
        if (!red || m_redTime < 20.0f)
        {
            return;
        }
        const float size = m_settings.m_cellSize * static_cast<float>(m_settings.m_chunkCells) * 2.0f;
        const int rx = cx >= 0 ? cx / 2 : (cx - 1) / 2, ry = cy >= 0 ? cy / 2 : (cy - 1) / 2;
        const float x0 = static_cast<float>(rx) * size, y0 = static_cast<float>(ry) * size;
        AZ::Vector3 to = me;
        constexpr float Edge = 1.2f;
        if (me.GetX() < x0 + Edge) { to.SetX(me.GetX() + size - 2.0f * Edge - 0.5f); }
        else if (me.GetX() > x0 + size - Edge) { to.SetX(me.GetX() - size + 2.0f * Edge + 0.5f); }
        if (me.GetY() < y0 + Edge) { to.SetY(me.GetY() + size - 2.0f * Edge - 0.5f); }
        else if (me.GetY() > y0 + size - Edge) { to.SetY(me.GetY() - size + 2.0f * Edge + 0.5f); }
        if (to.IsClose(me))
        {
            return;
        }
        AZ::Entity* entity = nullptr;
        AZ::ComponentApplicationBus::BroadcastResult(entity, &AZ::ComponentApplicationRequests::FindEntity, m_followEntity);
        if (auto* player = entity ? entity->FindComponent<FirstPersonControllerComponent>() : nullptr)
        {
            player->Teleport(to, 0.0f, 0.0f, false, false);
            AZ_Printf("NoclipProtocol", "Level 0: the Red Room closes on itself (%.1f %.1f -> %.1f %.1f)", me.GetX(), me.GetY(), to.GetX(), to.GetY());
        }
    }

    // Level 0's dark figure (the wiki: "wanderers describe dark figures stalking them through corridors"; scopophobia
    // is common). Now and then (sooner as sanity falls) it stands somewhere down a hall you can see along, 14-28 m off,
    // a little to one side of where you're looking, facing you. While it's in view, being watched wears at you. Look
    // straight at it, or come close, and it's simply gone; then, a while later, it's somewhere else.
    void EndlessLevelComponent::UpdateDarkFigure(float deltaTime, const AZ::Vector3& me)
    {
        auto* spawner = AzFramework::SpawnableEntitiesInterface::Get();
        auto* registry = AZ::SettingsRegistry::Get();
        if (!spawner)
        {
            return;
        }
        if (!m_figureAsset.GetId().IsValid())
        {
            AZ::Data::AssetId id;
            AZ::Data::AssetCatalogRequestBus::BroadcastResult(id, &AZ::Data::AssetCatalogRequests::GetAssetIdByPath, "prefabs/figure/darkfigure.spawnable",
                azrtti_typeid<AzFramework::Spawnable>(), false);
            if (id.IsValid())
            {
                m_figureAsset = AZ::Data::AssetManager::Instance().GetAsset<AzFramework::Spawnable>(id, AZ::Data::AssetLoadBehavior::PreLoad);
            }
            return;
        }
        if (!m_figureAsset.IsReady())
        {
            return;
        }
        AZ::Quaternion rot = AZ::Quaternion::CreateIdentity();
        AZ::TransformBus::EventResult(rot, m_followEntity, &AZ::TransformBus::Events::GetWorldRotationQuaternion);
        const AZ::Vector3 fwd3 = rot.TransformVector(AZ::Vector3(0.0f, 1.0f, 0.0f));
        const float flen = std::hypot(fwd3.GetX(), fwd3.GetY());
        const float fx = flen > 0.01f ? fwd3.GetX() / flen : 0.0f, fy = flen > 0.01f ? fwd3.GetY() / flen : 1.0f;
        // Is the line from the player to (x, y) clear of every wall and pillar (eye height)?
        auto clear = [&](float x, float y)
        {
            const float ax = me.GetX(), ay = me.GetY();
            for (const auto& [key, chunk] : m_chunks)
            {
                for (const Level0::Box& b : chunk.m_solids)
                {
                    if (b.m_cz + b.m_sz * 0.5f < 1.2f)
                    {
                        continue; // low things: you see over them
                    }
                    // the segment against the box (slab test), the box a little smaller so the figure can stand by a wall
                    const float hx = b.m_sx * 0.5f - 0.05f, hy = b.m_sy * 0.5f - 0.05f;
                    float t0 = 0.0f, t1 = 1.0f;
                    const float d[2] = { x - ax, y - ay }, o[2] = { ax - b.m_cx, ay - b.m_cy }, h[2] = { hx, hy };
                    bool hit = true;
                    for (int i = 0; i < 2 && hit; ++i)
                    {
                        if (std::fabs(d[i]) < 1.0e-5f)
                        {
                            hit = std::fabs(o[i]) <= h[i];
                            continue;
                        }
                        float a = (-h[i] - o[i]) / d[i], c = (h[i] - o[i]) / d[i];
                        if (a > c) { AZStd::swap(a, c); }
                        t0 = AZStd::max(t0, a);
                        t1 = AZStd::min(t1, c);
                        hit = t0 <= t1;
                    }
                    if (hit)
                    {
                        return false;
                    }
                }
            }
            return true;
        };
        if (m_figureUp)
        {
            m_figureTime += deltaTime;
            const float dx = m_figureAt.GetX() - me.GetX(), dy = m_figureAt.GetY() - me.GetY();
            const float dist = std::hypot(dx, dy);
            const float facing = dist > 0.01f ? (dx * fx + dy * fy) / dist : 1.0f; // cos of the angle off where you look
            const bool seen = facing > 0.64f && clear(m_figureAt.GetX(), m_figureAt.GetY()); // within ~50 degrees
            if (seen && registry)
            {
                double add = 0.0;
                registry->Get(add, "/NoclipProtocol/Player/SanityAdd");
                registry->Set("/NoclipProtocol/Player/SanityAdd", add - 0.004 * deltaTime); // being watched
            }
            m_figureStare = (seen && facing > 0.985f) ? m_figureStare + deltaTime : 0.0f; // straight at it (~10 degrees)
            if (m_figureStare > 0.35f || dist < 9.0f || m_figureTime > 12.0f)
            {
                spawner->DespawnAllEntities(m_figureTicket);
                m_figureUp = false;
                m_figureNext = 0.0f;
                if (m_figureStare > 0.35f && registry)
                {
                    double add = 0.0;
                    registry->Get(add, "/NoclipProtocol/Player/SanityAdd");
                    registry->Set("/NoclipProtocol/Player/SanityAdd", add - 0.015);
                }
                AZ_Printf("NoclipProtocol", "Level 0: the dark figure is gone (%s)", m_figureStare > 0.35f ? "looked at" : dist < 9.0f ? "too close" : "time");
            }
            return;
        }
        if (m_figureNext <= 0.0f)
        {
            double sanity = 1.0;
            if (registry)
            {
                registry->Get(sanity, "/NoclipProtocol/Hud/player.sanity");
            }
            const float base = 50.0f + 90.0f * static_cast<float>(AZStd::clamp(sanity, 0.0, 1.0)); // 50 s at no sanity, 140 s at full
            m_figureNext = base * (0.7f + 0.6f * static_cast<float>(std::rand() % 100) / 100.0f);
        }
        m_figureNext -= deltaTime;
        if (m_figureNext > 0.0f && !s_figureNow)
        {
            return;
        }
        s_figureNow = false;
        // where: down a clear line, to one side of the view
        for (int attempt = 0; attempt < 16; ++attempt)
        {
            const float side = (static_cast<float>(std::rand() % 100) / 100.0f - 0.5f) * 1.1f; // up to ~30 degrees either way
            const float dist = 14.0f + static_cast<float>(std::rand() % 140) / 10.0f;
            const float c = std::cos(side), sn = std::sin(side);
            const float dx = fx * c - fy * sn, dy = fx * sn + fy * c;
            const float x = me.GetX() + dx * dist, y = me.GetY() + dy * dist;
            if (!clear(x, y))
            {
                continue;
            }
            m_figureAt = AZ::Vector3(x, y, 0.0f);
            m_figureTicket = AzFramework::EntitySpawnTicket(m_figureAsset);
            const float yaw = std::atan2(-(me.GetX() - x), me.GetY() - y); // facing you
            SpawnBox(m_figureTicket, Level0::Box{ x, y, 0.0f, 1.0f, 1.0f, 1.0f }, false, yaw);
            m_figureUp = true;
            m_figureTime = 0.0f;
            m_figureStare = 0.0f;
            AZ_Printf("NoclipProtocol", "Level 0: a dark figure at %.1f %.1f (%.0f m)", x, y, dist);
            return;
        }
        m_figureNext = 5.0f; // nowhere clear right now: soon again
    }

    // Level 2's unreasonably hot stretches (the wiki): in one it's hard to breathe; staying hurts (a little damage every
    // couple of seconds), and the HUD says so once.
    void EndlessLevelComponent::UpdateUtilityHalls(float deltaTime)
    {
        if (m_settings.m_style != 2 || m_settings.m_catalog >= 0 || m_mainMenu || !m_followEntity.IsValid())
        {
            return;
        }
        AZ::Vector3 me = AZ::Vector3::CreateZero();
        AZ::TransformBus::EventResult(me, m_followEntity, &AZ::TransformBus::Events::GetWorldTranslation);
        int cx = 0, cy = 0;
        Level0::WorldToChunk(m_settings, me.GetX(), me.GetY(), cx, cy);
        auto* registry = AZ::SettingsRegistry::Get();
        if (!Level0::Level2Hot(m_settings, cx, cy) || !registry)
        {
            m_heatTime = 0.0f;
            return;
        }
        if (m_heatTime == 0.0f)
        {
            double now = 0.0;
            registry->Get(now, "/NoclipProtocol/Hud/time");
            registry->Set("/NoclipProtocol/Hud/toast", AZStd::string("It's unbearably hot here..."));
            registry->Set("/NoclipProtocol/Hud/toast.until", now + 3.0);
        }
        const float before = m_heatTime;
        m_heatTime += deltaTime;
        if (std::floor(m_heatTime / 2.0f) != std::floor(before / 2.0f))
        {
            double damage = 0.0;
            registry->Get(damage, "/NoclipProtocol/Player/Damage");
            registry->Set("/NoclipProtocol/Player/Damage", damage + 3.0);
        }
    }

    void EndlessLevelComponent::UpdateHums(float deltaTime)
    {
        for (size_t i = 0; i < m_pendingHums.size();)
        {
            PendingHum& hum = m_pendingHums[i];
            hum.m_delay -= deltaTime;
            if (hum.m_delay > 0.0f)
            {
                ++i;
                continue;
            }
            AZ::Data::Asset<MiniAudio::SoundAsset> asset;
            MiniAudio::MiniAudioPlaybackRequestBus::EventResult(asset, hum.m_entity, &MiniAudio::MiniAudioPlaybackRequests::GetSoundAsset);
            if (asset.IsReady())
            {
                MiniAudio::MiniAudioPlaybackRequestBus::Event(hum.m_entity, &MiniAudio::MiniAudioPlaybackRequests::Play);
                m_humEntities.push_back(hum.m_entity);
            }
            else if (++hum.m_tries < 20)
            {
                hum.m_delay = 0.25f; // still loading (or its chunk is gone): try again shortly, then give up
                ++i;
                continue;
            }
            m_pendingHums[i] = m_pendingHums.back();
            m_pendingHums.pop_back();
        }
    }

    void EndlessLevelComponent::DespawnChunk(Chunk& chunk)
    {
        RemoveSolidBodies(chunk);
        if (auto* spawner = AzFramework::SpawnableEntitiesInterface::Get())
        {
            for (auto& ticket : chunk.m_tickets)
            {
                if (ticket.IsValid())
                {
                    spawner->DespawnAllEntities(ticket);
                }
            }
        }
        chunk.m_tickets.clear();
        if (auto* spawner = AzFramework::SpawnableEntitiesInterface::Get())
        {
            for (auto& ticket : chunk.m_exitTickets)
            {
                if (ticket.IsValid())
                {
                    spawner->DespawnAllEntities(ticket);
                }
            }
        }
        chunk.m_exitTickets.clear();
        chunk.m_exits.clear();
        if (auto* spawner = AzFramework::SpawnableEntitiesInterface::Get())
        {
            for (auto& pickup : chunk.m_pickups)
            {
                if (pickup.m_ticket.IsValid())
                {
                    spawner->DespawnAllEntities(pickup.m_ticket);
                }
            }
        }
        chunk.m_pickups.clear();
        if (auto* spawner = AzFramework::SpawnableEntitiesInterface::Get())
        {
            for (auto& ticket : chunk.m_clutter)
            {
                if (ticket.IsValid())
                {
                    spawner->DespawnAllEntities(ticket);
                }
            }
        }
        chunk.m_clutter.clear();
    }

    void EndlessLevelComponent::UpdatePickups(const AZ::Vector3& at)
    {
        auto* registry = AZ::SettingsRegistry::Get();
        if (!registry || m_mainMenu || m_settings.m_style > 2)
        {
            return;
        }
        // The nearest supply within reach.
        Chunk* bestChunk = nullptr;
        int best = -1;
        float bestD = 1.6f * 1.6f;
        for (auto& [key, chunk] : m_chunks)
        {
            for (int i = 0; i < static_cast<int>(chunk.m_pickups.size()); ++i)
            {
                const float dx = chunk.m_pickups[i].m_at.GetX() - at.GetX();
                const float dy = chunk.m_pickups[i].m_at.GetY() - at.GetY();
                if (dx * dx + dy * dy < bestD)
                {
                    bestD = dx * dx + dy * dy;
                    best = i;
                    bestChunk = &chunk;
                }
            }
        }
        Base::State& base = Base::Get();
        // In the base: the pieces you can use ([E]) and a delivered crate, if nearer than any supply.
        int use = -1;
        if (m_buildEnabled)
        {
            float useD = 1.9f * 1.9f;
            for (int i = 0; i < static_cast<int>(base.m_placed.size()); ++i)
            {
                const Base::Placed& p = base.m_placed[i];
                const Base::ItemInfo& info = Base::Info(p.m_kind);
                if (info.m_use == Base::Use::None)
                {
                    continue;
                }
                const float dx = p.m_x - at.GetX();
                const float dy = p.m_y - at.GetY();
                const float d = AZStd::max(0.0f, std::sqrt(dx * dx + dy * dy) - 0.5f * AZStd::max(info.m_sizeX, info.m_sizeY));
                if (d * d < useD)
                {
                    useD = d * d;
                    use = i;
                }
            }
            if (m_crateUp)
            {
                const float dx = base.m_breachX + 0.4f - at.GetX();
                const float dy = base.m_breachY + 1.5f - at.GetY();
                if (dx * dx + dy * dy < 2.0f * 2.0f && dx * dx + dy * dy < useD + 0.01f)
                {
                    use = -2;
                    useD = dx * dx + dy * dy;
                }
            }
            if (use != -1 && best >= 0 && bestD < useD)
            {
                use = -1;
            }
        }
        const bool near = best >= 0 && use == -1;
        AZ::u64 nearId = near ? (Key(bestChunk->m_x, bestChunk->m_y) ^ (static_cast<AZ::u64>(bestChunk->m_pickups[best].m_index + 1) << 48)) : 0;
        if (use != -1)
        {
            nearId = 0xB0000000ull + static_cast<AZ::u64>(use + 8);
        }
        if (near != m_pickupPrompt || nearId != m_promptPickup || use != m_useTarget)
        {
            m_pickupPrompt = near;
            m_promptPickup = nearId;
            m_useTarget = use;
            AZStd::string verb, item, target;
            if (near)
            {
                verb = "Pick up";
                item = Base::SupplyName(bestChunk->m_pickups[best].m_kind);
                target = "pickup";
            }
            else if (use == -2)
            {
                verb = "Open";
                item = "Foundation crate";
                target = "use";
            }
            else if (use >= 0)
            {
                const Base::Placed& p = base.m_placed[use];
                target = "use";
                switch (Base::Info(p.m_kind).m_use)
                {
                case Base::Use::Rest: verb = "Rest"; item = "Army cot"; break;
                case Base::Use::Craft: verb = "Make"; item = "Flashlight battery \xc2\xb7 Scrap 2 \xc2\xb7 Wire 1"; break;
                case Base::Use::Study: verb = "Study"; item = "Research desk"; break;
                case Base::Use::Radio: verb = "Call"; item = "Foundation requisitions"; target = "radio"; break;
                case Base::Use::Store: verb = "Check"; item = Base::Info(p.m_kind).m_name; break;
                default: break;
                }
            }
            registry->Set("/NoclipProtocol/Hud/interact.verb", verb);
            registry->Set("/NoclipProtocol/Hud/interact.item", item);
            registry->Set("/NoclipProtocol/Hud/interact.target", target);
        }
        double now = 0.0;
        registry->Get(now, "/NoclipProtocol/Hud/time");
        auto say = [&](const AZStd::string& text)
        {
            registry->Set("/NoclipProtocol/Hud/toast", text);
            registry->Set("/NoclipProtocol/Hud/toast.until", now + 3.0);
        };
        if (base.m_useRequested)
        {
            base.m_useRequested = false;
            if (m_useTarget == -2)
            {
                say(base.OpenCrate());
            }
            else if (m_useTarget >= 0 && m_useTarget < static_cast<int>(base.m_placed.size()))
            {
                const Base::Placed& p = base.m_placed[m_useTarget];
                switch (Base::Info(p.m_kind).m_use)
                {
                case Base::Use::Rest:
                    if (base.m_restReady > 0.0f)
                    {
                        say(AZStd::string::format("YOU CAN'T SLEEP YET \xc2\xb7 %d:%02d", static_cast<int>(base.m_restReady) / 60, static_cast<int>(base.m_restReady) % 60));
                    }
                    else
                    {
                        double add = 0.0;
                        registry->Get(add, "/NoclipProtocol/Player/SanityAdd");
                        registry->Set("/NoclipProtocol/Player/SanityAdd", add + 0.4);
                        base.m_restReady = 120.0f;
                        say("YOU REST A WHILE \xc2\xb7 SANITY +40%");
                    }
                    break;
                case Base::Use::Craft:
                    if (base.m_scrap < 2 || base.m_wire < 1)
                    {
                        say("NOT ENOUGH \xc2\xb7 A BATTERY TAKES SCRAP 2 \xc2\xb7 WIRE 1");
                    }
                    else
                    {
                        base.m_scrap -= 2;
                        base.m_wire -= 1;
                        if (base.m_craftQueue == 0)
                        {
                            base.m_craftLeft = 45.0f;
                        }
                        base.m_craftQueue += 1;
                        base.Save();
                        say(AZStd::string::format("WORKBENCH \xc2\xb7 FLASHLIGHT BATTERY \xc3\x97%d QUEUED", base.m_craftQueue));
                    }
                    break;
                case Base::Use::Study:
                    say(base.Study(base.ResearchDone(0) ? 1 : 0));
                    break;
                case Base::Use::Store:
                    say(AZStd::string::format("BASE STORAGE %d / %d", base.Stored(), base.m_storageMax));
                    break;
                default:
                    break;
                }
            }
            m_promptPickup = ~0ull; // refresh the prompt
        }
        if (!base.m_pickRequested)
        {
            return;
        }
        base.m_pickRequested = false;
        if (!near)
        {
            return;
        }
        Chunk::LivePickup& pickup = bestChunk->m_pickups[best];
        // How much: scrap 2-4, wire 1-2, fuel 1, Almond Water 1, a document, a sample. Into the backpack (20 per trip),
        // Almond Water into your pocket.
        int amount = 1;
        switch (pickup.m_kind)
        {
        case 0: amount = 2 + pickup.m_index % 3; break;
        case 1: amount = 1 + pickup.m_index % 2; break;
        default: break;
        }
        AZStd::string text;
        if (pickup.m_kind != 3)
        {
            const int room = Base::State::PackMax - base.Carried();
            if (room <= 0)
            {
                say("BACKPACK FULL \xc2\xb7 20 / 20 \xc2\xb7 TAKE IT BACK TO THE BASE");
                return;
            }
            amount = AZStd::min(amount, room);
            base.m_pack[AZStd::clamp(pickup.m_kind, 0, 5)] += amount;
            static const char* const names[6] = { "SCRAP", "WIRE", "FUEL", "", "FOUNDATION DOCUMENT", "ODD SAMPLE" };
            if (pickup.m_kind == 4)
            {
                base.m_docsFound += 1;
            }
            if (pickup.m_kind == 5)
            {
                base.m_samplesFound += 1;
            }
            text = AZStd::string::format("+%d %s \xc2\xb7 BACKPACK %d / 20", amount, names[AZStd::clamp(pickup.m_kind, 0, 5)], base.Carried());
        }
        else
        {
            base.m_almondWater += 1;
            text = "+1 ALMOND WATER \xc2\xb7 [Q] DRINK";
        }
        if (auto* spawner = AzFramework::SpawnableEntitiesInterface::Get(); spawner && pickup.m_ticket.IsValid())
        {
            spawner->DespawnAllEntities(pickup.m_ticket);
        }
        m_collected.insert(Key(bestChunk->m_x, bestChunk->m_y) ^ (static_cast<AZ::u64>(pickup.m_index + 1) << 48));
        bestChunk->m_pickups.erase(bestChunk->m_pickups.begin() + best);
        m_pickupPrompt = false;
        m_promptPickup = 0;
        registry->Set("/NoclipProtocol/Hud/interact.verb", AZStd::string());
        registry->Set("/NoclipProtocol/Hud/interact.item", AZStd::string());
        registry->Set("/NoclipProtocol/Hud/interact.target", AZStd::string());
        say(text);
        base.Save();
    }
} // namespace NoclipProtocol
