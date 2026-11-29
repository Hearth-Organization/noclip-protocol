"""Each catalog level's recipe from its wiki page (Docs/WikiLevels/README.md): read by Levels/catalog.py, which writes
Gem/Source/Level/LevelRecipes.h. The generator (Level0::ApplyCatalog) uses it over the layout's defaults.

  ceiling, cell       meters (ceiling height, cell size)
  open                share of the maze's inner walls knocked out (1 = wide open)
  rooms, pillars      chance of a big room per chunk / of a pillar (outdoors: a tree, house or lamp) at a corner
  clutter, scatter    per cell: something standing about / small things lying about
  wall                walls this tall (outdoors: fences, hedges, ruins); 0 = to the ceiling
  spacing             a light every N cells
  trees, houses       outdoors: of every 100 landmarks, how many are trees and houses (the rest street lamps)
  props               clutter kinds (Tools/Clutter/make_clutter.py names), "Name:weight" (weight 1 if left out)
  scenes              little scenes made of clutter (LivingRoom, Classroom, ...), same form
Anything left out keeps the layout's value.
"""

R = {}


def r(n, **kw):
    R[n] = kw


# ---- Levels 3-13 (already the wiki's)
r(3, ceiling=2.6, open=0.1, clutter=0.5, scatter=0.3, props="ElectricalCabinet:4 BreakerPanel:4 JunctionBox:4 CableSpool:3 SmallCableSpool:3 GaugePanel:3 PipeJunction:3 FuseBox:3 Toolbox RustyBarrel:2 ValveWheel:2", scenes="Workshop")
r(4, ceiling=3.0, open=0.55, rooms=0.6, clutter=0.25, scatter=0.1, props="WaterCooler:6 VendingMachine:5 OfficeChair:1 FilingCabinet:2 OfficePlant:2 CubicleWall:2 WallClock:2", scenes="WaitingRoom:2 OfficeIsland:1")
r(5, ceiling=3.6, open=0.3, rooms=0.5, clutter=0.55, scatter=0.15, props="Couch:4 Armchair:4 Bookshelf:3 UprightPiano:2 Gramophone:3 RecordPlayer:2 GrandfatherClock:2 FloorLamp:3 CoffeeTable:2 RoundTable:2 Rug:3 LuggagePile:2 Suitcase:2 StandingMirror:2", scenes="LivingRoom:2 Dining:2")
r(6, ceiling=2.8, open=0.05, clutter=0.0, scatter=0.0)
r(7, ceiling=6.0, open=1.0, rooms=1.0, pillars=0.15, clutter=0.03, scatter=0.0, props="Bookshelf CoffeeTable Armchair")
r(8, ceiling=6.0, open=0.35, pillars=0.9, clutter=0.15, scatter=0.1, props="Lantern:3 RagPile CampfireRing Backpack TinCans", scenes="AbandonedCamp")
r(10, open=1.0, pillars=0.12, trees=60, houses=40, clutter=0.02, props="HoseReel WreckedCar PalletStack")
r(11, open=1.0, pillars=0.5, trees=10, houses=70, clutter=0.25, scatter=0.15, props="PickupTruck:1 TrashBags:1 CarBlue:3 CarRed:3 CarGrey:3 TaxiCab:2 WhiteVan:2 FireHydrant:3 NewspaperBox:2 ParkBench:3 PublicBin:3 BusStopSign:2 TrafficCone:2 JerseyBarrier:2 Scaffolding:1 Mailbox:2 ParkingMeter:2 PhoneBooth:1")
r(12, ceiling=4.0, cell=6.0, open=1.0, rooms=1.0, pillars=0.0, clutter=0.15, scatter=0.0, props="LoneDoor:3 RoundTable:2 PlasticChair:2 Armchair:2 FloorLamp:2 KitchenTable:2 KitchenChair:2 Dresser:2 FloatingChair:1 UpsideDownTable:1 DoorInWall:1")
r(13, ceiling=2.6, cell=4.0, open=0.15, rooms=0.4, clutter=0.6, scatter=0.25, props="Couch:3 CrtTv:4 KitchenTable:2 KitchenChair:3 Fridge:2 Stove:2 SingleBed:2 Dresser:2 Nightstand:2 CardboardBoxes:4 TrashBags:2 Recliner:2 Toilet:1 PedestalSink:1", scenes="LivingRoom:3 Kitchenette:3 Bedroom:2")

# ---- 14-36
r(14, open=1.0, pillars=0.7, trees=100, houses=0, clutter=0.0)
r(15, ceiling=4.0, cell=4.0, open=0.25, rooms=0.5, clutter=0.3, scatter=0.15, props="ElectricalCabinet:2 GaugePanel:2 ValveManifold:2 BreakerPanel:2 PipeJunction:2 ServerRack:2 PumpUnit:2 PortableGenerator:2 IbcTank:2 AirCompressor:2 ChemicalDrums:2 CableSpool:2 MedicalCabinet:2 HazmatSuit:2 FilingCabinet:2 Whiteboard:2 OfficeDesk:2 Gurney:2 ConferenceTable:2 IvStand:2 OfficeChair:2 Lockers:2 Wardrobe:2 BunkBed:2 ArmyCot:2 KitchenCounter:2 Stove:2 Fridge:2 SinkCabinet:2 Dishwasher:2 KitchenTable:2 KitchenChair:2 ShelvingRack:2 StoreShelf:2 FileBoxes:2 WrappedCrates:2 FoundationCrate:2 PalletStack:2 JerryCans:2 CardboardBoxes:2 CampfireRing:2 BodyBag:2 FallenSoldier:2 Papers:2 Wrenches:2 RagPile:2 TablePile:2 ChairTower:2")
r(16, open=1.0, pillars=0.6, trees=100, houses=0, clutter=0.0)
r(17, ceiling=2.6, cell=4.0, open=0.05, clutter=0.45, scatter=0.2, props="ValveWheel:2 BunkBed:2 Lockers:2 SleepingBag:2 KitchenCounter:2 Stove:2 SinkCabinet:2 Fridge:2 KitchenTable:2 KitchenChair:2 DirtyDishes:2 RadioTransmitter:2 GaugePanel:2 FilingCabinet:2 ElectricalCabinet:2 OfficeDesk:2 FieldRadio:2 OfficeChair:2 ValveManifold:2 PipeJunction:2 BreakerPanel:2 JunctionBox:2 WaterHeater:2 PumpUnit:2 Toolbox:2 ShelvingRack:2 WrappedCrates:2 AmmoCrate:2 CardboardBoxes:2 FoundationCrate:2 HospitalBed:2 MedicalCabinet:2 BodyBag:2")
r(18, ceiling=2.8, cell=3.0, open=0.4, rooms=0.6, clutter=0.7, scatter=0.4, props="ToyChest:2 DollHouse:2 LowBookcase:2 Chalkboard:2 Aquarium:2 RockingHorse:2 BeanBag:2 ToyBlocks:2 RedBall:2 TeddyBear:2 Tricycle:2 Rug:2 Stroller:2 Balloons:2 SchoolDesk:2 Globe:2 Crib:2 Mattress:2 RockingChair:2 PartyTable:2 PlasticChair:2 GiftBoxes:2 StoreShelf:2")
r(19, ceiling=2.4, cell=4.0, open=0.35, rooms=0.4, pillars=0.0, clutter=0.55, scatter=0.25, props="CardboardBoxes:5 FileBoxes:3 LowBookcase:3 Couch:2 Loveseat:2 RoundTable:2 CoffeeTable:2 BeanBag:1 RockingChair:2 Suitcase:2 LuggagePile:2 ChristmasTree:1 StandingMirror:1 Birdcage:1 DollHouse:1 Rug:2 Gramophone:1 RecordPlayer:1 ToyChest:1 GrandfatherClock:1 Armchair:2")
r(20, ceiling=3.2, cell=4.0, open=0.4, rooms=0.5, clutter=0.5, scatter=0.15, props="Lockers:2 PublicBin:2 Couch:2 WaitingChairs:2 VendingMachine:2 WaterCooler:2 ReceptionDesk:2 KitchenTable:2 PlasticChair:2 WindowToNothing:2 OfficePlant:2 CoffeeTable:2 Armchair:2 RoundTable:2 ArcadeCabinet:2 PinballMachine:2 ClawMachine:2 PhotoBooth:2 Jukebox:2")
r(21, ceiling=3.0, cell=3.0, open=0.0, clutter=0.15, scatter=0.0, props="LoneDoor:3 DoorInWall:6 PlasticChair:1 OfficeDesk:1 OfficeChair:1")
r(22, ceiling=3.0, cell=8.0, open=0.7, pillars=0.8, clutter=0.55, scatter=0.3, props="WreckedCar:2 CarGrey:2 CarBlue:2 ShoppingCart:2 RebarBundle:2 CinderBlocks:2 CementBags:2 TireStack:2 OilBarrel:2 TrashBags:2 CampTent:2 PalletPile:2 SleepingBag:2 CampfireRing:2 Lantern:2 CoolerBox:2 Backpack:2")
r(23, ceiling=7.0, open=0.4, pillars=0.9, trees=100, houses=0, clutter=0.1, scatter=0.05, props="RagPile:1 Lantern:1")
r(24, open=1.0, pillars=0.0, trees=0, houses=0, clutter=0.0, props="CableSpool:1")
r(25, ceiling=4.5, cell=4.0, open=0.4, rooms=0.7, clutter=0.6, scatter=0.25, props="ArcadeCabinet:8 PinballMachine:3 ClawMachine:2 FallenVendingMachine:2 WaterHeater:2 CardboardBoxes:2 ShelvingRack:1")
r(26, ceiling=2.7, cell=4.0, open=0.3, rooms=0.6, clutter=0.6, scatter=0.4, props="Balloons:3 PartyTable:3 GiftBoxes:3 PlasticChair:2 Jukebox:1 SingleBed:2 Nightstand:2 LuggagePile:2 TrashBags:2 Papers:2")
r(27, ceiling=6.0, cell=4.0, open=0.5, pillars=0.0, trees=0, houses=0, clutter=0.0, scatter=0.0, props="Lantern:1")
r(28, open=1.0, pillars=0.0, trees=0, houses=0, clutter=0.0)
r(29, open=1.0, pillars=0.0, trees=0, houses=0, clutter=0.0)
r(30, open=1.0, pillars=0.0, trees=0, houses=0, clutter=0.0)
r(31, ceiling=5.0, cell=8.0, open=0.85, rooms=0.9, pillars=0.0, clutter=0.35, scatter=0.25, props="ParkBench:2 PublicBin:2 ArcadeCabinet:2 ClawMachine:1 PinballMachine:1 Jukebox:1 SnackShelf:1 IceMachine:1 VendingMachine:1 RoundTable:1 PlasticChair:1 ProjectorScreen:1 WaitingChairs:1 CheckoutCounter:1 StoreShelf:1 PairOfShoes:1")
r(32, open=1.0, pillars=0.0, trees=0, houses=0, clutter=0.0)
r(33, ceiling=6.0, cell=8.0, open=0.6, rooms=0.6, pillars=0.0, clutter=0.45, scatter=0.25, props="ParkBench:2 PublicBin:2 InfoKiosk:1 OfficePlant:2 Stanchions:1 PottedFern:2 WetFloorSign:1 ShoppingCart:1 TrashBags:1 FallenCeilingTiles:1 ClothesRack:2 Mannequin:2 MannequinTorso:1 StoreShelf:2 SnackShelf:1 ShelvingRack:1 KitchenCounter:1 IceMachine:1 RoundTable:1 PlasticChair:1 CheckoutCounter:1")
r(34, ceiling=2.3, cell=4.0, open=0.0, clutter=0.15, scatter=0.25, props="Bucket:2 RagPile:2 TinCans:2 TrashBags:1")
r(35, ceiling=3.0, cell=8.0, open=0.9, pillars=0.9, clutter=0.25, scatter=0.05, props="CarGrey:2 CarBlue:1 CarRed:1 TaxiCab:1 WhiteVan:2 PickupTruck:1 WreckedCar:1 TrafficCone:2 ParkingMeter:1 TicketMachine:1")
r(36, ceiling=6.0, cell=8.0, open=0.8, rooms=0.6, pillars=0.5, clutter=0.45, scatter=0.25, props="WaitingChairs:6 LuggagePile:4 Suitcase:4 Stanchions:4 InfoKiosk:2 FlatMonitor:2 ReceptionDesk:2 PottedFern:2 OfficePlant:2 WetFloorSign:1 ShoppingCart:1 VendingMachine:2 WallClock:2 PublicBin:2", scenes="WaitingRoom:3")

# ---- 37-60
r(37, ceiling=4.0, open=0.7, rooms=0.8, pillars=0.4, clutter=0.0, scatter=0.0)
r(38, ceiling=3.0, cell=8.0, open=0.4, clutter=0.3, scatter=0.2, props="AirCompressor:1 AmmoCrate:1 Aquarium:1 ArcadeCabinet:1 Armchair:1 ArmyCot:1 Backpack:1 Balloons:1 BeanBag:1 Birdcage:1 BodyBag:1 BreakerPanel:1 Bucket:1 BunkBed:1 BusStopSign:1 CableSpool:1 CampTent:1 CampfireRing:1 CarBlue:1 CarGrey:1 CarRed:1 CardboardBoxes:1 CementBags:1 ChairTower:1 Chalkboard:1 CheckoutCounter:1 ChemicalDrums:1 ChristmasTree:1 CinderBlocks:1 ClawMachine:1 ClothesRack:1 CoffeeTable:1 ConferenceTable:1 CoolerBox:1 Couch:1 Crib:1 CrtTv:1 DirtyDishes:1 Dishwasher:1 DollHouse:1 DoorInWall:1 Dresser:1 ElectricalCabinet:1 FallenCeilingTiles:1 FallenSoldier:1 FallenVendingMachine:1 FieldRadio:1 FileBoxes:1 FilingCabinet:1 FireHydrant:1 FlatMonitor:1 FloatingChair:1 FloorLamp:1 FoundationCrate:1 Fridge:1 FuseBox:1 GaugePanel:1 GiftBoxes:1 Globe:1 Gramophone:1 GrandfatherClock:1 Gurney:1 HazmatSuit:1 HoseReel:1 HospitalBed:1 IbcTank:1 IceMachine:1 InfoKiosk:1 IvStand:1 JerryCans:1 JerseyBarrier:1 Jukebox:1 JunctionBox:1 KitchenChair:1 KitchenCounter:1 KitchenTable:1 Lantern:1 Lockers:1 LoneDoor:1 Loveseat:1 LowBookcase:1 LuggagePile:1 Mailbox:1 Mannequin:1 MannequinTorso:1 Mattress:1 MedicalCabinet:1 NewspaperBox:1 Nightstand:1 OfficeChair:1 OfficeDesk:1 OfficePlant:1 OilBarrel:1 PairOfShoes:1 PalletPile:1 PalletStack:1 Papers:1 ParkBench:1 ParkingMeter:1 PartyTable:1 PedestalSink:1 PhoneBooth:1 PhotoBooth:1 PickupTruck:1 PinballMachine:1 PipeJunction:1 PlasticChair:1 PortableGenerator:1 PottedFern:1 ProjectorScreen:1 PublicBin:1 PumpUnit:1 RadioTransmitter:1 RagPile:1 RebarBundle:1 ReceptionDesk:1 Recliner:1 RecordPlayer:1 RedBall:1 RockingChair:1 RockingHorse:1 RoundTable:1 Rug:1 RustyBarrel:1 Scaffolding:1 SchoolDesk:1 ServerRack:1 ShelvingRack:1 ShoppingCart:1 SingleBed:1 SinkCabinet:1 SleepingBag:1 SmallCableSpool:1 SnackShelf:1 Stanchions:1 StandingMirror:1 StoreShelf:1 Stove:1 Stroller:1 Suitcase:1 TablePile:1 TaxiCab:1 TeddyBear:1 TinCans:1 TireStack:1 Toilet:1 Toolbox:1 ToyBlocks:1 ToyChest:1 TrafficCone:1 TrashBags:1 Tricycle:1 UpsideDownTable:1 ValveManifold:1 ValveWheel:1 VendingMachine:1 WaitingChairs:1 WallClock:1 Wardrobe:1 WaterCooler:1 WaterHeater:1 WetFloorSign:1 WhiteVan:1 Whiteboard:1 WindowToNothing:1 WrappedCrates:1 WreckedCar:1 Wrenches:1")
r(39, open=1.0, pillars=0.7, trees=100, houses=0, clutter=0.0)
r(40, ceiling=3.5, open=0.6, rooms=0.8, clutter=0.6, scatter=0.3, props="ArcadeCabinet:7 PinballMachine:2 VendingMachine:2 WallTv:2 PartyTable:3 PlasticChair:3 Balloons:2 ClawMachine:2 Jukebox:1", scenes="Party:3")
r(41, ceiling=8.0, open=1.0, rooms=1.0, pillars=0.1, clutter=0.03, scatter=0.0, props="CableSpool StreetLamp")
r(42, open=1.0, pillars=0.15, trees=0, houses=0, clutter=0.0)
r(43, ceiling=4.0, open=0.6, rooms=0.6, clutter=0.25, scatter=0.15, props="Aquarium:5 ParkBench:2 MopBucket:2 WetFloorSign:2 FlatMonitor:1 PottedFern:2")
r(44, ceiling=3.5, cell=6.0, open=0.4, rooms=0.5, clutter=0.45, scatter=0.3, props="StoreShelf:4 ClothesRack:2 CheckoutCounter:2 ShoppingCart:2 FallenCeilingTiles:4 MannequinTorso:2 ChemicalDrums:1 TrashBags:2")
r(45, ceiling=3.0, open=0.4, rooms=0.6, clutter=0.4, scatter=0.15, props="OfficeDesk:4 OfficeChair:4 CubicleWall:3 FilingCabinet:2 WaterCooler:1 Photocopier:1 OfficePlant:2", scenes="OfficeIsland:3")
r(46, open=1.0, pillars=0.1, wall=1.6, trees=5, houses=0, clutter=0.01, props="CampTent")
r(47, open=1.0, pillars=0.9, trees=100, houses=0, clutter=0.0)
r(48, open=1.0, pillars=0.25, trees=55, houses=45, clutter=0.05, props="ParkBench:2 CoolerBox:2 Umbrella:2 LuggagePile:1")
r(49, ceiling=2.4, cell=3.0, open=0.0, wall=2.0, clutter=0.55, scatter=0.35, props="Sandbags:6 AmmoCrate:4 FieldRadio:2 ArmyCot:2 FallenSoldier:2 JerryCans:2 Lantern:2 CampfireRing:1", scenes="MtfOutpost:3 FallenPatrol:2")
r(50, open=1.0, pillars=0.03, trees=0, houses=0, clutter=0.2, scatter=0.02, props="WreckedCar:4 CarBlue:3 CarRed:3 CarGrey:3 PickupTruck:2 TrafficBarrels:1 RoadSign:1")
r(51, ceiling=8.0, open=0.4, pillars=0.8, rooms=0.5, clutter=0.25, scatter=0.2, props="Lantern:3 Bucket:2 RagPile:1 Backpack:1")
r(52, ceiling=1.9, cell=3.0, open=0.2, pillars=0.7, clutter=0.05, scatter=0.1, props="CampfireRing:2 Backpack Papers")
r(53, ceiling=2.6, open=0.35, rooms=0.5, clutter=0.75, scatter=0.3, props="Couch:3 FlatTvStand:3 KitchenTable:2 KitchenChair:3 Fridge:2 Stove:1 SingleBed:2 Dresser:2 WallClock:2 Rug:2 Birdcage:1", scenes="LivingRoom:4 Kitchenette:3 Bedroom:3")
r(54, ceiling=9.0, open=0.05, clutter=0.15, scatter=0.2, props="FallenCeilingTiles:2 Bucket:2 CardboardBoxes:1 StairsToNowhere:2")
r(55, ceiling=3.0, open=0.35, rooms=0.6, clutter=0.7, scatter=0.25, props="RoundTable:5 KitchenChair:6 KitchenCounter:3 Stove:2 SinkCabinet:2 DirtyDishes:2 Jukebox:1 PottedFern:1", scenes="Dining:6 Kitchenette:2")
r(56, ceiling=6.0, open=0.4, pillars=0.8, clutter=0.08, scatter=0.05, props="FoundationCrate:3 WrappedCrates:1 Lantern:1")
r(57, ceiling=5.0, cell=6.0, open=0.5, rooms=0.6, clutter=0.25, scatter=0.0, props="PottedFern:3 RoundTable:1 Stanchions:3 ParkBench:2 OfficePlant:2")
r(58, ceiling=5.0, open=0.5, rooms=0.6, clutter=0.35, scatter=0.25, props="VendingMachine:3 PlasticChair:3 RoundTable:2 PottedFern:2 WetFloorSign:3 Lockers:2 CardboardBoxes:2 MopBucket:1")
r(59, ceiling=10.0, open=1.0, rooms=1.0, pillars=0.0, clutter=0.0, scatter=0.0)
r(60, open=1.0, pillars=0.25, wall=1.0, trees=0, houses=0, clutter=0.15, props="CementBags:2 ScissorLift:1 TrafficBarrels:2 ParkBench:3 JerseyBarrier:1")

# ---- 61-99
r(61, open=1.0, pillars=0.35, trees=70, houses=30, clutter=0.06, props="ParkBench:3 InfoKiosk:3 PublicBin:2 CoolerBox:1")
r(62, open=1.0, pillars=0.8, wall=3.0, trees=95, houses=5, clutter=0.04, props="DogBed RedBall SwingSet")
r(63, open=1.0, pillars=0.1, trees=60, houses=0, clutter=0.04, props="ParkBench")
r(64, ceiling=2.7, open=0.25, rooms=0.4, clutter=0.6, scatter=0.25, props="GrandfatherClock:4 PileOfClocks:4 WallClock:4 Bookshelf:3 Couch:2 Armchair:2 Dresser:2 RockingChair:1 UpsideDownTable:1", scenes="LivingRoom:2 Bedroom:2")
r(65, open=1.0, pillars=0.8, trees=100, houses=0, clutter=0.0)
r(66, ceiling=4.0, cell=6.0, open=0.3, rooms=0.5, clutter=0.35, scatter=0.05, props="Aquarium:8 PottedFern:3 ParkBench:2 FallenExitSign:1")
r(67, ceiling=3.0, cell=5.0, open=0.9, rooms=1.0, pillars=0.0, clutter=0.6, scatter=0.2, props="CheckoutCounter:3 SnackShelf:4 RoundTable:3 KitchenChair:3 Toaster:1 Kettle:1", scenes="Dining:2")
r(68, ceiling=6.0, cell=8.0, open=0.5, rooms=0.7, clutter=0.45, scatter=0.1, props="WaitingChairs:6 ProjectorScreen:2 SnackShelf:1 Stanchions:2")
r(69, open=1.0, pillars=0.02, wall=4.0, trees=0, houses=0, clutter=0.3, props="WreckedCar:4 CarGrey:3 CarRed:2 PickupTruck:2 WhiteVan:1")
r(70, open=1.0, pillars=0.55, trees=20, houses=70, clutter=0.25, scatter=0.1, props="CarBlue:3 CarGrey:3 PickupTruck:2 FireHydrant:2 Mailbox:2 StreetLamp:2 ParkBench:1 PublicBin:2")
r(71, ceiling=2.3, open=0.3, clutter=0.35, scatter=0.25, props="WaterHeater:3 WashingMachine:2 StorageBins:4 CardboardBoxes:4 Bicycle:1 PaintCans:2 StepLadder:1 BreakerPanel:2")
r(72, ceiling=5.0, open=0.35, pillars=0.85, clutter=0.05, scatter=0.1, props="RagPile Lantern")
r(73, open=1.0, pillars=0.2, wall=3.0, trees=40, houses=60, clutter=0.0)
r(74, ceiling=4.5, cell=4.0, open=0.15, rooms=0.6, clutter=0.35, scatter=0.15, props="WaitingChairs:6 Stanchions:2 SnackShelf:2 ElevatorDoors:1 StepLadder:1")
r(75, ceiling=3.0, open=0.35, rooms=0.5, clutter=0.4, scatter=0.35, props="ToyBlocks:3 RedBall:2 Tricycle:2 TeddyBear:3 PlasticChair:2 FallenCeilingTiles:2 UpsideDownTable:1 WindowToNothing:2")
r(76, open=1.0, pillars=0.35, trees=55, houses=45, clutter=0.03, props="PalletStack HoseReel")
r(77, open=1.0, pillars=0.3, wall=1.1, trees=60, houses=40, clutter=0.0)
r(78, ceiling=2.6, cell=3.0, open=0.1, clutter=0.45, scatter=0.35, props="FlatMonitor:3 CrtMonitorPile:2 GaugePanel:3 ElectricalCabinet:3 SleepingBag:3 ArmyCot:2 Lockers:2 OxygenTank:2 FloatingChair:1", scenes="MtfOutpost:1")
r(79, ceiling=2.8, open=0.15, rooms=0.6, clutter=0.7, scatter=0.25, props="HospitalBed:4 Gurney:3 IvStand:3 MedicalCabinet:3 Wheelchair:2 OxygenTank:2 WaitingChairs:2 FoldingScreen:2 WallClock:1", scenes="Hospital:5 WaitingRoom:2")
r(80, open=1.0, pillars=0.6, trees=75, houses=25, clutter=0.04, props="Mailbox LoneDoor StairsToNowhere")
r(81, ceiling=2.7, open=0.4, rooms=0.6, clutter=0.6, scatter=0.25, props="Rug:4 Armchair:3 Couch:2 FloorLamp:3 LowBookcase:2 RockingChair:2 DollHouse:1 TeddyBear:2 SingleBed:2", scenes="LivingRoom:3 Bedroom:3")
r(82, ceiling=8.0, cell=6.0, open=0.6, rooms=0.6, pillars=0.6, clutter=0.6, scatter=0.25, props="StoreShelf:4 SnackShelf:3 CheckoutCounter:4 ShoppingBasket:3 ClothesRack:2 WrappedCrates:2 CardboardBoxes:2 PalletJack:1")
r(83, ceiling=2.2, cell=3.0, open=0.0, clutter=0.55, scatter=0.25, props="BunkBed:4 Lockers:3 GaugePanel:3 ValveManifold:3 ValveWheel:3 KitchenCounter:1 RoundTable:1 FirstAidBox:1")
r(84, open=0.6, pillars=0.15, wall=4.0, trees=60, houses=0, clutter=0.03, props="ParkBench:2 FoundationCrate:1 Armchair:1")
r(85, open=1.0, pillars=0.3, trees=20, houses=30, clutter=0.12, props="WreckedCar:2 TireStack:3 TrashBags:4 PublicBin:2 TrafficCone:2 RoadSign:1")
r(86, ceiling=3.0, open=0.35, rooms=0.5, clutter=0.6, scatter=0.25, props="OfficeDesk:5 OfficeChair:5 CubicleWall:4 FilingCabinet:2 Photocopier:1 WaterCooler:1 ConferenceTable:1 Whiteboard:1 OfficePlant:2 ElevatorDoors:1", scenes="OfficeIsland:4 WaitingRoom:1")
r(87, ceiling=3.0, cell=3.0, open=0.0, clutter=0.25, scatter=0.15, props="RoundTable:3 DoorInWall:4 WallClock:3 GrandfatherClock:1")
r(88, open=1.0, pillars=0.8, trees=100, houses=0, clutter=0.0)
r(89, open=0.8, pillars=0.6, wall=1.2, trees=80, houses=0, clutter=0.08, props="ParkBench:3 PublicBin:2 StreetLamp:2 CampTent:2 ToiletInTheOpen:1")
r(90, ceiling=2.6, open=0.35, rooms=0.5, clutter=0.7, scatter=0.2, props="Couch:2 FlatTvStand:2 KitchenTable:2 KitchenChair:3 Fridge:1 SingleBed:2 Dresser:2 Bathtub:1 Toilet:1 PedestalSink:1", scenes="LivingRoom:3 Kitchenette:2 Bedroom:3 Laundry:1")
r(91, open=1.0, pillars=0.08, trees=50, houses=50, clutter=0.01, props="ParkBench")
r(92, ceiling=2.6, cell=3.0, open=0.05, clutter=0.55, scatter=0.3, props="ArmyCot:4 Lockers:3 CrtMonitorPile:2 FieldRadio:2 AmmoCrate:3 FoundationCrate:2 RadioTransmitter:1 JerryCans:2 PipeJunction:2", scenes="MtfOutpost:3 FallenPatrol:1")
r(93, open=1.0, pillars=0.3, wall=1.5, trees=70, houses=0, clutter=0.08, props="CampTent:4 Backpack:2 FallenSoldier:1 SleepingBag:2")
r(95, ceiling=4.0, cell=3.0, open=0.05, clutter=0.45, scatter=0.25, props="EngineBlock:3 ValveManifold:3 PipeJunction:3 PumpUnit:3 GaugePanel:2 ChemicalDrums:2 OilBarrel:3")
r(96, ceiling=2.8, open=0.4, rooms=0.6, clutter=0.35, scatter=0.25, props="Armchair:2 Rug:3 LowBookcase:2 RoundTable:2 Dresser:1 StandingMirror:1", scenes="LivingRoom:2 Bedroom:2")
r(97, open=1.0, pillars=0.15, wall=0.9, trees=20, houses=10, clutter=0.0)
r(98, open=1.0, pillars=0.6, trees=0, houses=85, clutter=0.15, props="StreetLamp:3 CarGrey:2 CarRed:1 PublicBin:2 NewspaperBox:2 ParkBench:1")
r(99, open=1.0, pillars=0.25, trees=0, houses=70, clutter=0.08, props="WreckedCar:2 RustyBarrel:3 OilBarrel:2 TireStack:1")
