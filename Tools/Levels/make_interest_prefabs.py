#!/usr/bin/env python3
"""Writes Prefabs/Interest/<Name>.prefab for Level 42's place of interest (Tools/Levels/make_interest.py): a mesh and its material, no
collider (the trunks, barns and sheds are made solid by the layout's blockers). EndlessLevelComponent spawns them
(Level0Layout BuildPlaceOfInterest, kinds 80-86).

  python3 Tools/Levels/make_interest_prefabs.py ASSETDB   (Cache/assetdb.sqlite from the PC, after it processed the models)
"""
import json
import random
import sqlite3
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "Tools" / "Monsters"))
from make_monster_prefab import _guid  # noqa: E402

NAMES = ("PillarA", "PillarB", "PillarC", "SpireIsland", "StackedHouses", "BlackPier", "Whirlpool")


def model_product(db, folder, name):
    """(product path, sub id) of the model: Blender's export names it default_<name>_<uuid>_.fbx.azmodel."""
    con = sqlite3.connect(f"file:{db}?mode=ro", uri=True)
    for (product, sub) in con.execute("SELECT ProductName, SubID FROM Products"):
        path = product.split("/", 1)[-1]
        if path.startswith(folder + "/") and path.endswith(".fbx.azmodel"):
            return path, sub & 0xFFFFFFFF
    raise SystemExit(f"{folder}: model not processed yet")


def main():
    db = sys.argv[1]
    for name in NAMES:
        folder = f"assets/models/interest/{name.lower()}"
        rnd = random.Random(name + "-interest")
        nid = lambda: rnd.getrandbits(63)
        comps = {t: {"$type": t, "Id": nid()} for t in (
            "EditorEntitySortComponent", "EditorInspectorComponent", "EditorLockComponent", "EditorOnlyEntityComponent",
            "EditorPendingCompositionComponent", "EditorPrefabComponent", "EditorVisibilityComponent",
            "EditorDisabledCompositionComponent", "EditorEntityIconComponent")}
        comps["TransformComponent"] = {"$type": "{27F1E1A1-8D9D-4C3B-BD3A-AFB9762449C0} TransformComponent", "Id": nid(),
                                       "Parent Entity": ""}
        hint, sub = model_product(db, folder, name)
        comps["AZ::Render::EditorMeshComponent"] = {
            "$type": "AZ::Render::EditorMeshComponent", "Id": nid(),
            "Controller": {"Configuration": {"IsRayTracingEnabled": True, "ModelAsset": {
                "assetId": {"guid": _guid(f"{folder}/{name.lower()}.fbx"), "subId": sub},
                "assetHint": hint}}}}
        comps["EditorMaterialComponent"] = {
            "$type": "EditorMaterialComponent", "Id": nid(),
            "Controller": {"Configuration": {"materials": {"{}": {"MaterialAsset": {
                "assetId": {"guid": _guid(f"{folder}/{name.lower()}.material")},
                "assetHint": f"{folder}/{name.lower()}.azmaterial"}}}}}}
        prefab = {"ContainerEntity": {"Id": "ContainerEntity", "Name": name, "Components": comps}, "Entities": {}}
        out = ROOT / "Prefabs" / "Interest" / f"{name}.prefab"
        out.parent.mkdir(parents=True, exist_ok=True)
        out.write_text(json.dumps(prefab, indent=4) + "\n")
        print(f"wrote {out.relative_to(ROOT)}")


if __name__ == "__main__":
    main()
