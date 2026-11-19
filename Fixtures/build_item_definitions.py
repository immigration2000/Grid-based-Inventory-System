"""Build a bounded item DataTable import from a DeltaForceAsset data snapshot.

python Fixtures/build_item_definitions.py --source-dir <DeltaForceAsset checkout or data folder>
The source snapshot used for this import is recorded in ItemDefinitionImportReport.json.
"""

import argparse
import collections
import hashlib
import json
import math
import re
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SOURCE_REF = "cc4931efa10aef3d0911f3ee2307ec854a46edd7"
MATERIAL = {"Craftwork": "Valuable", "Medical Item": "Medical", "Energy Fuel": "Fuel",
            "Electronic Product": "Electronics", "Household Item": "Household",
            "Tool & Material": "Tool", "Intel": "Intel"}
MEDICAL = {"heal": "Healing", "surgery": "Surgery", "bandage": "Bandage",
           "painkiller": "Painkiller", "repair": "RepairKit", "booster": "Booster"}
WEAPONS = {"gunRifle": "Rifle", "gunSMG": "SMG", "gunMP": "Marksman", "gunSniper": "Sniper",
           "gunLMG": "LMG", "gunShotgun": "Shotgun", "gunPistol": "Pistol"}
FILES = ["collectibles.json", "attachments.json", "slotLayouts.json", "armor.json",
         "consumables.json", "ammo.json", "guns.json", "keys.json", "ammo_raw.json"]


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def normalize(value):
    return re.sub(r"[^a-z0-9]", "", value.lower())


def choose(rows, limit, pinned):
    by_id = {str(row["id"]): row for row in rows}
    selected = {key: by_id[key] for key in sorted(pinned) if key in by_id}
    if len(selected) > limit:
        raise ValueError("Existing fixture references exceed the requested category limit")
    groups = collections.defaultdict(list)
    for row in sorted(rows, key=lambda x: int(x["id"])):
        if str(row["id"]) not in selected:
            groups[(row.get("type", row.get("category", "")), row.get("grade", 0))].append(row)
    while len(selected) < min(limit, len(rows)):
        for key in sorted(groups):
            if groups[key]:
                row = groups[key].pop(0)
                selected[str(row["id"])] = row
                if len(selected) == limit:
                    break
    return sorted(selected.values(), key=lambda x: int(x["id"]))


def referenced_ids():
    found = set()
    def visit(value):
        if isinstance(value, dict):
            if "ItemDefinitionID" in value:
                found.add(str(value["ItemDefinitionID"]))
            for child in value.values():
                visit(child)
        elif isinstance(value, list):
            for child in value:
                visit(child)
    for path in (ROOT / "Fixtures").rglob("*.json"):
        if path.name not in {"ItemDefinitionImportReport.json", "DT_ItemDefinition.ContainerTest.json"}:
            visit(read(path))
    return found


def build(source_dir):
    sources, source_info = {}, {}
    for filename in FILES:
        candidates = [source_dir / filename, source_dir / "data" / filename,
                      source_dir / "raw" / filename, source_dir / "data/raw" / filename]
        path = next((p for p in candidates if p.is_file()), None)
        if path is None:
            raise FileNotFoundError(filename + " not found in source snapshot")
        sources[filename] = read(path)
        raw = path.read_bytes()
        source_info[filename] = {"SHA256": hashlib.sha256(raw).hexdigest()}
    original = {r["Name"]: r for r in read(ROOT / "DT_ItemDefinition.json")}
    fixture_rows = read(ROOT / "Fixtures/DT_ItemDefinition.ContainerTest.json")
    test_rows = [r for r in fixture_rows if r["Name"].startswith("Test_Container_")]
    pinned = referenced_ids()
    icons = list((ROOT / "Content/Asset/Texture/Icons").rglob("*.uasset"))
    icon_fallbacks, defaults, mappings = [], [], {}
    result = []
    raw_ammo = {str(r["objectID"]): r for r in sources["ammo_raw.json"]}

    def icon_for(group, item_id, name, data):
        existing = original.get(item_id, {}).get("Icon") if group not in {"keys", "attachments"} else None
        if existing:
            path = ROOT / (existing.split(".")[0].replace("/Game/", "Content/") + ".uasset")
            if path.is_file():
                if "/Sample/" in existing:
                    icon_fallbacks.append({"ID": item_id, "Name": name, "SourceIcon": data.get("icon"), "Reason": "existing project placeholder"})
                return existing
        folders = {"ammo": "Ammo", "guns": "Guns", "armor": "Armor", "containers": "Gear",
                   "consumables": "Consumables", "collectibles": "Collectibles"}
        folder = folders.get(group)
        wanted = name
        if group == "ammo":
            wanted = re.sub(r"_[0-9]+$", "", Path(data["icon"]).stem.removeprefix("T_"))
        if group == "guns":
            wanted = re.sub(r" (Compact Assault Rifle|Assault Rifle|Battle Rifle|Submachine Gun|General Machine Gun|Light Machine Gun|Marksman Rifle|Sniper Rifle|Shotgun|Pistol)$", "", wanted)
        if group == "armor":
            wanted = re.sub(r" (Helmet|Vest|Body Armor|Armor)$", "", wanted)
        if group == "containers":
            wanted = wanted.replace("Chest Rig", "").replace("Backpack", "")
        matches = []
        if folder:
            for path in icons:
                if path.relative_to(ROOT / "Content/Asset/Texture/Icons").parts[0] != folder:
                    continue
                if group == "armor" and path.parent.name != ("Helmet" if data["type"] == "helmet" else "BodyArmor"):
                    continue
                suffix = path.stem.removeprefix("T_Icon_Ammo_") if group == "ammo" else path.stem.split("_", 4)[-1]
                if normalize(suffix) == normalize(wanted):
                    matches.append(path)
        if len(matches) == 1:
            path = matches[0]
            package = "/Game/" + path.relative_to(ROOT / "Content").with_suffix("").as_posix()
            return package + "." + path.stem
        icon_fallbacks.append({"ID": item_id, "Name": name, "SourceIcon": data.get("icon"),
                               "Reason": "matching local texture unavailable"})
        return "/Game/Asset/Texture/Icons/Sample/T_Sample.T_Sample"

    def add(group, data, category, x, y, level, traits=(), weight=None):
        item_id = str(data["id"])
        name = data.get("name", data.get("nameEn"))
        if weight is None:
            weight = data.get("weight")
        if weight in {None, ""}:
            weight = original.get(item_id, {}).get("Weight", 1.0)
            defaults.append({"ID": item_id, "Field": "Weight", "Value": weight,
                             "Reason": "source unavailable; existing project value or 1.0 test default"})
        stack = 60 if group == "ammo" else 1
        defaults.append({"ID": item_id, "Field": "MaxStack", "Value": stack,
                         "Reason": "project test policy; not verified per-item game stack limit"})
        row = {"Name": item_id, "DisplayName": name, "CategoryTag": {"TagName": category},
               "ItemTags": {"GameplayTags": [{"TagName": t} for t in traits], "ParentTags": []},
               "ItemSize": {"X": int(x), "Y": int(y)}, "Icon": icon_for(group, item_id, name, data),
               "Weight": float(weight), "MaxStack": stack, "ItemLevel": int(level)}
        result.append(row)
        mappings[item_id] = {"Group": group, "SourceCategory": data.get("type", data.get("categoryKey", data.get("category", data.get("cls", data.get("itemType")))))}

    for row in choose(sources["collectibles.json"], 100, pinned):
        add("collectibles", row, "Item.Category.Material." + MATERIAL[row["type"]], row["length"], row["width"], row["grade"])
    for row in choose(sources["attachments.json"], 100, pinned):
        add("attachments", row, "Item.Category.Attachment", row["length"], row["width"], row["grade"])
    for item_id, row in sorted(sources["slotLayouts.json"].items()):
        kind = "ChestRig" if row["itemType"] == "chest" else "Backpack"
        add("containers", {**row, "id": item_id}, "Item.Category.Container." + kind,
            row["itemSize"]["length"], row["itemSize"]["width"], row["itemLevel"],
            ("Item.Trait.HasStorage", "Item.Trait.Equipable"))
    for row in sources["armor.json"]:
        add("armor", row, "Item.Category.Equipment." + ("Helmet" if row["type"] == "helmet" else "Armor"),
            row["length"], row["width"], row["grade"], ("Item.Trait.Equipable",))
    for row in sources["consumables.json"]:
        add("consumables", row, "Item.Category.Medical." + MEDICAL[row["categoryKey"]], row["sizeW"], row["sizeH"],
            row["grade"], ("Item.Trait.Consumable",))
    for row in sources["ammo.json"]:
        raw = raw_ammo[row["id"]]
        add("ammo", row, "Item.Category.Ammo", raw["length"], raw["width"], row["grade"], weight=raw.get("weight"))
    for row in sources["guns.json"]:
        add("guns", row, "Item.Category.Weapon." + WEAPONS[row["cls"]], row["length"], row["width"], row["grade"],
            ("Item.Trait.Equipable",))
    for row in sources["keys.json"]:
        add("keys", row, "Item.Category.Key", row["length"], row["width"], row["grade"])
    real_counts = collections.Counter(m["Group"] for m in mappings.values())
    if real_counts != {"collectibles": 100, "attachments": 100, "containers": 45, "armor": 48,
                       "consumables": 30, "ammo": 71, "guns": 50, "keys": 59}:
        raise ValueError("Unexpected category counts: " + str(real_counts))
    for row in test_rows:
        result.append({**row, "ItemLevel": row.get("ItemLevel", 0)})
    result.sort(key=lambda r: (not r["Name"].isdigit(), int(r["Name"]) if r["Name"].isdigit() else r["Name"]))
    ids = [r["Name"] for r in result]
    if len(set(ids)) != len(ids):
        raise ValueError("Duplicate row names")
    if pinned - set(ids):
        raise ValueError("Missing existing fixture IDs: " + str(sorted(pinned - set(ids))))
    registered = set()
    for path in (ROOT / "Config").rglob("*.ini"):
        registered.update(re.findall(r'GameplayTagList=\(Tag="([^"]+)"', path.read_text(encoding="utf-8-sig")))
    for row in result:
        tags = [row["CategoryTag"]["TagName"]] + [t["TagName"] for t in row["ItemTags"]["GameplayTags"]]
        if any(t not in registered for t in tags) or min(row["ItemSize"].values()) <= 0:
            raise ValueError("Invalid category/trait/size: " + row["Name"])
        if not math.isfinite(row["Weight"]) or row["Weight"] < 0 or row["MaxStack"] < 1 or row["ItemLevel"] < 0:
            raise ValueError("Invalid numeric data: " + row["Name"])
        asset = row["Icon"].split(".")[0].replace("/Game/", "Content/") + ".uasset"
        if not (ROOT / asset).is_file():
            raise ValueError("Missing local icon: " + asset)
    report = {"SourceRepository": "https://github.com/immigration2000/DeltaForceAsset", "SourceRef": SOURCE_REF,
              "SourceFiles": source_info, "Counts": dict(real_counts), "RealItemCount": sum(real_counts.values()),
              "FixtureContainerCount": len(test_rows), "TotalRows": len(result),
              "Selection": "Keep existing fixture references, then round-robin by source subcategory and grade, stable numeric ID order",
              "PinnedFixtureIDs": sorted(pinned), "ItemMappings": mappings, "IconFallbacks": icon_fallbacks,
              "DefaultedFields": defaults, "Excluded": "World loot-container actors are separate from inventory items",
              "ItemLevel": "Source grade/itemLevel; a source value of zero is retained as unknown/ungraded, not changed to one"}
    return result, report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source-dir", required=True, type=Path)
    args = parser.parse_args()
    rows, report = build(args.source_dir)
    for path, value in [(ROOT / "DT_ItemDefinition.Expanded.json", rows),
                        (ROOT / "Fixtures/DT_ItemDefinition.ContainerTest.json", rows),
                        (ROOT / "Fixtures/ItemDefinitionImportReport.json", report)]:
        path.write_text(json.dumps(value, ensure_ascii=False, indent=2) + "\n", encoding="utf-8", newline="\n")
    print(json.dumps({"Rows": len(rows), "Counts": report["Counts"], "FixtureContainers": report["FixtureContainerCount"],
                      "PlaceholderIcons": len(report["IconFallbacks"])}, ensure_ascii=False))


if __name__ == "__main__":
    main()
