"""Build DT import JSON and deterministic login fixtures from the supplied handoff.

Run from any directory: python Fixtures/build_container_fixtures.py [--check]
Only JSON/Markdown fixtures are generated; Unreal assets are never edited.
"""

import argparse
import copy
import json
import re
import uuid
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
FIXTURES = ROOT / "Fixtures"
ZERO = "00000000-0000-0000-0000-000000000000"
SOURCE = "DeltaForce_CardHolder_SafeBox_ExpansionCrate_Handoff_2026-11-11.md"
SPECS = [
    ("File_Basic", "Basic File Box", 4, "File", "Folder", "T_MainStash"),
    ("Weapon_Intermediate", "Intermediate Weapon Crate", 6, "Weapon", "Weapon/Attachment", "T_PremiumWeaponCrate"),
    ("Weapon_Premium", "Premium Weapon Crate", 8, "Weapon", "Weapon/Attachment", "T_PremiumWeaponCrate"),
    ("Weapon_GTI", "G.T.I. Weapon Crate", 12, "Weapon", "Weapon/Attachment", "T_GTIWeaponCrate"),
    ("Material_Rookie", "Rookie's Material Crate", 2, "Material", "Collectible", "T_GTIMaterialCrate"),
    ("Material_Basic", "Basic Material Crate", 4, "Material", "Collectible", "T_GTIMaterialCrate"),
    ("Material_Intermediate", "Intermediate Material Crate", 6, "Material", "Collectible", "T_GTIMaterialCrate"),
    ("Material_Premium", "Premium Material Crate", 10, "Material", "Collectible", "T_GTIMaterialCrate"),
    ("Material_GTI", "G.T.I. Material Crate", 16, "Material", "Collectible", "T_GTIMaterialCrate"),
    ("Medical_Basic", "Basic Med Crate", 4, "Medical", "Meds", "T_PremiumMedCrate"),
    ("Medical_Premium", "Premium Med Crate", 8, "Medical", "Meds", "T_PremiumMedCrate"),
    ("Gear_Intermediate", "Intermediate Gear Crate", 6, "Gear", "Gear", "T_PremiumGearCrate"),
    ("Gear_Premium", "Premium Gear Crate", 8, "Gear", "Gear", "T_PremiumGearCrate"),
    ("Gear_GTI", "G.T.I. Gear Crate", 14, "Gear", "Gear", "T_GTIGearCrate"),
    ("Ammo_Basic", "Basic Ammo Crate", 4, "Ammo", "Ammo", "T_PremiumAmmoCrate"),
    ("Ammo_Premium", "Premium Ammo Crate", 8, "Ammo", "Ammo", "T_PremiumAmmoCrate"),
    ("Item_Premium", "Premium Item Crate", 8, "Item", "Weapon/Attachment/Gear/Collectible/Keycard/Meds/Ammo/Folder", "T_MainStash"),
    ("Item_GTI", "G.T.I. Item Crate", 10, "Item", "Weapon/Attachment/Gear/Collectible/Keycard/Meds/Ammo/Folder", "T_MainStash"),
    ("Collectible_Intermediate", "Intermediate Collectible Crate", 6, "Collectible", "Gold and Red Collectibles", "T_GTIMaterialCrate"),
    ("Collectible_Premium", "Premium Collectible Crate", 12, "Collectible", "Gold and Red Collectibles", "T_GTIMaterialCrate"),
]
SAFE_BOXES = [("Basic", 2, 1), ("Advanced", 2, 2), ("Premium", 3, 2), ("Ultimate", 3, 3)]
HOLDERS = [("Basic", 4), ("Advanced", 6), ("Premium", 9), ("Top", 12), ("SpecOps", 15)]


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def grid(x, y, px=0, py=0):
    return {"GridSize": {"X": x, "Y": y}, "GridPosition": {"X": px, "Y": py}}


def guid(kind, name):
    return str(uuid.uuid5(uuid.NAMESPACE_URL, "grid-inventory-fixture/" + kind + "/" + name))


def location(kind=0, container=ZERO, index=-1, x=0, y=0, rotated=False, slot="None"):
    return {"LocationType": kind, "ContainerGUID": container, "GridIndex": index,
            "CellPosition": {"X": x, "Y": y}, "bRotated": rotated,
            "EquipmentSlotTag": {"TagName": slot}}


def icon(name, stash=True):
    folder = "/Game/Asset/Texture/Icons/" + ("Stash/" if stash else "")
    return folder + name + "." + name


def build_outputs():
    layouts = read(ROOT / "DT_ContainerLayout.json")
    expanded_items = ROOT / "DT_ItemDefinition.Expanded.json"
    base_items = read(expanded_items if expanded_items.is_file() else ROOT / "DT_ItemDefinition.json")
    original = read(FIXTURES / "LoginResponse.SingleStash.json")
    catalog = []
    additions = []
    test_items = []

    def add(name, display, grids, group, storage, icon_path, accommodates, **extra):
        additions.append({"Name": name, "Grids": grids})
        test_id = "Test_Container_" + name
        category = "Item.Category.Container.StorageBox" if group == "Expansion" else "Item.Category.Container.SecureCase"
        test_items.append({"Name": test_id, "DisplayName": display, "CategoryTag": {"TagName": category},
                           "ItemTags": {"GameplayTags": [{"TagName": "Item.Trait.HasStorage"}], "ParentTags": []},
                           "ItemSize": {"X": 1, "Y": 1}, "Icon": icon_path, "Weight": 0, "MaxStack": 1,
                           "ItemLevel": 0})
        catalog.append({"LayoutRowName": name, "DisplayName": display, "Group": group,
                        "StorageTag": storage, "Capacity": sum(g["GridSize"]["X"] * g["GridSize"]["Y"] for g in grids),
                        "TestItemDefinitionID": test_id, "Icon": icon_path,
                        "AccommodatesReference": accommodates, "Source": SOURCE, **extra})

    for key, display, height, family, allowed, texture in SPECS:
        exact_icon = key in {"Weapon_Premium", "Weapon_GTI", "Material_GTI", "Medical_Premium", "Gear_Premium", "Gear_GTI", "Ammo_Premium"}
        add("Stash_Expansion_" + key, display, [grid(9, height)], "Expansion",
            "Storage.Stash.Expansion." + family, icon(texture), allowed,
            Evidence="supplied_handoff_video_table", IconIsFallback=not exact_icon)
    for tier, x, y in SAFE_BOXES:
        add("SafeBox_" + tier, tier + " Safe Box", [grid(x, y)], "SafeBox", "Storage.SafeBox",
            icon("T_PocketSafe", False), "See existing policy; complete game restrictions unverified",
            EquipmentSlot="Slot.SafeBox", Evidence="supplied_handoff", IconIsFallback=True)
    for tier, count in HOLDERS:
        display = "Spec Ops" if tier == "SpecOps" else tier
        add("CardHolder_" + tier + "_PerMap", display + " Card Holder",
            [grid(1, 1, i % 5, i // 5) for i in range(count)], "CardHolder", "Storage.KeyHolder",
            icon("T_CardHolder", False), "Keycard", EquipmentSlot="Slot.KeyHolder", SlotsPerMap=count,
            Evidence="supplied_handoff; Basic/Premium/Top/SpecOps capacity user-provided",
            LayoutPresentation="development choice: isolated 1x1 slots, five columns; not verified game arrangement",
            RequiresExternalMapId=True, IconIsFallback=True)

    by_name = {r["Name"]: r for r in layouts}
    for row in additions:
        by_name[row["Name"]] = row
    # Pocket stays five independent slots. Never replace it with a contiguous 5x1 grid.
    expected_pocket = {"Name": "Pocket", "Grids": [grid(1, 1, i, 0) for i in range(5)]}
    if by_name.get("Pocket") != expected_pocket:
        raise ValueError("Pocket layout changed; reconcile its slot count before generating")
    layouts = list(by_name.values())
    # ST_ItemDefinition now includes ItemLevel. Retain it and avoid duplicating fixture rows.
    item_fields = {"Name", "DisplayName", "CategoryTag", "ItemTags", "ItemSize", "Icon", "Weight", "MaxStack", "ItemLevel"}
    generated_ids = {row["Name"] for row in test_items}
    merged_items = [{k: v for k, v in row.items() if k in item_fields}
                    for row in base_items if row["Name"] not in generated_ids] + test_items
    if expanded_items.is_file():
        merged_items.sort(key=lambda r: (not r["Name"].isdigit(), int(r["Name"]) if r["Name"].isdigit() else r["Name"]))
    definitions = {r["Name"]: r for r in merged_items}
    meta = {r["LayoutRowName"]: r for r in catalog}

    def sample(name, key=None, installed=-1, equipped=False, empty=False):
        key = key or name
        cid = guid("container", key)
        info = meta.get(name, {})
        storage = info.get("StorageTag", "Storage.Pocket" if name == "Pocket" else
                           "Storage.Backpack" if name.startswith("Backpack_") else
                           "Storage.ChestRig" if name.startswith("ChestRig_") else "Storage.Stash.Main")
        result = {"ContainerGUID": cid, "LayoutRowName": name, "Items": [],
                  "StorageTag": {"TagName": storage}, "ContainerLevel": 0, "InstalledSlotIndex": installed}
        test_id = info.get("TestItemDefinitionID")
        if test_id and (installed > 0 or equipped):
            result["InstalledBoxItem"] = {"ItemGUID": cid, "ItemDefinitionID": test_id, "Quantity": 1,
                "MaxDurability": 0, "CurrentDurability": 0,
                "Location": location(2, slot=info["EquipmentSlot"]) if equipped else location()}
        if empty:
            return result
        family = storage.rsplit(".", 1)[-1]
        candidates = {
            "Ammo": [("37100200001", False, 30), ("37110400001", False, 15)],
            "Weapon": [("18010000006", False, 1), ("18070000033", True, 1)],
            "Gear": [("11010006002", False, 1), ("11050005001", False, 1)],
            "Medical": [("14020000004", True, 1), ("14020000001", False, 1)],
            "SafeBox": [("15010010004", True, 1), ("15010010015", False, 1)],
            "File": [],  # Folder mapping is unresolved in the supplied material.
            "Collectible": [("15010050001", False, 1)],
        }.get(family, [("15010050001", False, 1), ("15010010004", True, 1), ("15010010015", False, 1)])
        if storage in {"Storage.Pocket", "Storage.KeyHolder"}:
            ids = ["15050100008", "15050100019"] if storage.endswith("KeyHolder") else ["15010010015", "15020010005"]
            candidates = [(ids[i % len(ids)], False, 1) for i in range(len(by_name[name]["Grids"]))]
        if len(by_name[name]["Grids"]) > 1 and storage not in {"Storage.Pocket", "Storage.KeyHolder"}:
            candidates += [("15010010015", False, 1)] * len(by_name[name]["Grids"])
        occupied = [set() for _ in by_name[name]["Grids"]]
        for number, (definition_id, rotated, quantity) in enumerate(candidates):
            size = definitions[definition_id]["ItemSize"]
            w, h = (size["Y"], size["X"]) if rotated else (size["X"], size["Y"])
            placed = False
            # Try a grid's lower-right edge first, then scan, to expose clipping errors.
            preferred = number % len(occupied)
            for index in [preferred] + [i for i in range(len(occupied)) if i != preferred]:
                bounds = by_name[name]["Grids"][index]["GridSize"]
                positions = [(bounds["X"] - w, bounds["Y"] - h)]
                positions += [(x, y) for y in range(bounds["Y"] - h + 1) for x in range(bounds["X"] - w + 1)]
                for x, y in positions:
                    if x < 0 or y < 0:
                        continue
                    cells = {(xx, yy) for xx in range(x, x + w) for yy in range(y, y + h)}
                    if occupied[index] & cells:
                        continue
                    occupied[index] |= cells
                    result["Items"].append({"ItemGUID": guid("item", key + "/" + str(number)),
                        "ItemDefinitionID": definition_id, "Quantity": quantity, "MaxDurability": 0,
                        "CurrentDurability": 0, "Location": location(1, cid, index, x, y, rotated)})
                    placed = True
                    break
                if placed:
                    break
        return result

    def login(expansions, safe="Premium", holder="Advanced"):
        response = copy.deepcopy(original)
        main = response["StashContainers"][0]
        main["Items"].append({"ItemGUID": guid("item", "main-bottom-right"), "ItemDefinitionID": "15010010015",
            "Quantity": 1, "MaxDurability": 0, "CurrentDurability": 0,
            "Location": location(1, main["ContainerGUID"], 0, 8, 44)})
        response["StashContainers"] = [main] + [sample("Stash_Expansion_" + name, installed=i + 1) for i, name in enumerate(expansions)]
        response["StashContainers"] += [sample("Pocket"), sample("SafeBox_" + safe, equipped=True),
                                        sample("CardHolder_" + holder + "_PerMap", equipped=True)]
        return response

    default_keys = ["Ammo_Premium", "Gear_Premium", "Medical_Premium", "Weapon_Premium", "Material_GTI"]
    default = login(default_keys)
    outputs = {ROOT / "DT_ContainerLayout.json": layouts,
               FIXTURES / "DT_ItemDefinition.ContainerTest.json": merged_items,
               FIXTURES / "ContainerLayoutSamples.json": [sample(row["Name"]) for row in layouts],
               FIXTURES / "LoginResponse.json": default,
               FIXTURES / "Profiles/LoginResponse.Default.json": default,
               FIXTURES / "Profiles/LoginResponse.AllExpansions.json": login([s[0] for s in SPECS])}
    drag_drop = copy.deepcopy(default)
    drag_main = drag_drop["StashContainers"][0]
    for definition_id, x in [("11080001001", 0), ("11070004003", 2)]:
        drag_main["Items"].append({"ItemGUID": guid("item", "drag-drop/" + definition_id),
            "ItemDefinitionID": definition_id, "Quantity": 1, "MaxDurability": 0, "CurrentDurability": 0,
            "Location": location(1, drag_main["ContainerGUID"], 0, x, 5)})
    drag_drop["EquippedItems"] = []
    outputs[FIXTURES / "Profiles/LoginResponse.DragDrop.json"] = drag_drop
    groups = {"FileWeapon": [s[0] for s in SPECS if s[3] in {"File", "Weapon"}],
              "Material": [s[0] for s in SPECS if s[3] == "Material"],
              "MedGear": [s[0] for s in SPECS if s[3] in {"Medical", "Gear"}],
              "AmmoItemCollectible": [s[0] for s in SPECS if s[3] in {"Ammo", "Item", "Collectible"}]}
    for group, keys in groups.items():
        outputs[FIXTURES / f"Profiles/LoginResponse.Crates.{group}.json"] = login(keys)
    # Test small layouts through the existing stash widget without changing production widgets.
    # In these explicitly named preview profiles only, the preview becomes the main display container.
    for name in ["Pocket"] + [r["LayoutRowName"] for r in catalog if r["Group"] != "Expansion"]:
        preview = copy.deepcopy(original)
        container = sample(name, key="preview/" + name, installed=0)
        container["StorageTag"] = {"TagName": "Storage.Stash.Main"}
        preview["MainStashContainerGUID"] = container["ContainerGUID"]
        preview["StashContainers"] = [container]
        outputs[FIXTURES / f"Profiles/Preview/LoginResponse.{name}.json"] = preview

    outputs[FIXTURES / "ContainerLayoutCatalog.json"] = {
        "SchemaVersion": 1, "SourceDocument": SOURCE, "SourceVideo": "2026-11-11 20-15-56.mp4",
        "Scope": "Supplied reference's 20 expansion crates, 4 safe boxes, 5 holders; not a complete current-game catalog",
        "ExistingRowsPreserved": [r["Name"] for r in layouts if r["Name"] not in meta],
        "Pocket": {"LayoutRowName": "Pocket", "Slots": 5, "SlotSize": [1, 1], "Source": "existing project layout"},
        "Rows": catalog,
        "TestDefinitionNotice": "Test_Container_* IDs, 1x1 carried size, zero weight and fallback icons are fixture-only values, not game item IDs/sizes.",
        "CardHolderContext": {"MapId": "TestMap_A", "Status": "external fixture context only; FStashData currently has no MapId field; no multi-map logic implemented"},
        "PolicyNotice": "AccommodatesReference is metadata only. No storage-policy/rarity/expiry/death-protection behavior is implemented by this layout JSON.",
        "DefaultContainerGUIDs": {c["LayoutRowName"]: c["ContainerGUID"] for c in default["StashContainers"]},
        "PreviewNotice": "Profiles/Preview temporarily show Pocket/SafeBox/CardHolder in the main stash widget for layout testing; never use as real player save data."}
    return outputs


def validate(outputs):
    layouts = {r["Name"]: r for r in outputs[ROOT / "DT_ContainerLayout.json"]}
    items_array = outputs[FIXTURES / "DT_ItemDefinition.ContainerTest.json"]
    items = {r["Name"]: r for r in items_array}
    if len(items) != len(items_array):
        raise ValueError("Duplicate item definition")
    tags_text = "\n".join(p.read_text(encoding="utf-8-sig") for p in (ROOT / "Config").rglob("*.ini"))
    registered = set(re.findall(r'GameplayTagList=\(Tag="([^"]+)"', tags_text))
    for row in items_array:
        if row["CategoryTag"]["TagName"] not in registered:
            raise ValueError("Unregistered category: " + row["Name"])
        for tag in row["ItemTags"]["GameplayTags"]:
            if tag["TagName"] not in registered:
                raise ValueError("Unregistered item trait: " + row["Name"])
        asset = row["Icon"].split(".")[0].replace("/Game/", "Content/") + ".uasset"
        if not (ROOT / asset).is_file():
            raise ValueError("Missing icon: " + asset)
    for row in layouts.values():
        for g in row["Grids"]:
            if min(g["GridSize"].values()) <= 0:
                raise ValueError("Invalid grid: " + row["Name"])

    def check_container(c, seen):
        cid = c["ContainerGUID"]
        if not uuid.UUID(cid).int or c["StorageTag"]["TagName"] not in registered:
            raise ValueError("Invalid container identity/tag")
        grids = layouts[c["LayoutRowName"]]["Grids"]
        occupied = [set() for _ in grids]
        for i in c["Items"]:
            if i["ItemGUID"] in seen or i["ItemGUID"] == cid or not uuid.UUID(i["ItemGUID"]).int:
                raise ValueError("Duplicate/invalid item GUID")
            seen.add(i["ItemGUID"])
            definition = items[i["ItemDefinitionID"]]
            loc = i["Location"]
            if loc["LocationType"] != 1 or loc["ContainerGUID"] != cid or not 1 <= i["Quantity"] <= definition["MaxStack"]:
                raise ValueError("Invalid item location/quantity")
            idx = loc["GridIndex"]
            if not 0 <= idx < len(grids):
                raise ValueError("Invalid grid index")
            w, h = definition["ItemSize"]["X"], definition["ItemSize"]["Y"]
            if loc["bRotated"]:
                w, h = h, w
            x, y = loc["CellPosition"]["X"], loc["CellPosition"]["Y"]
            size = grids[idx]["GridSize"]
            if min(x, y) < 0 or x + w > size["X"] or y + h > size["Y"]:
                raise ValueError("Item outside grid")
            cells = {(xx, yy) for xx in range(x, x + w) for yy in range(y, y + h)}
            if cells & occupied[idx]:
                raise ValueError("Overlapping items")
            occupied[idx] |= cells
        box = c.get("InstalledBoxItem")
        if box:
            if box["ItemGUID"] != cid or box["Quantity"] != 1 or cid in seen or box["ItemDefinitionID"] not in items:
                raise ValueError("Invalid mounted container item")
            seen.add(cid)

    for path, data in outputs.items():
        if not isinstance(data, dict) or "StashContainers" not in data:
            continue
        seen, ids, slots, equipment = set(), set(), set(), set()
        for c in data["StashContainers"]:
            cid = c["ContainerGUID"]
            if cid in ids:
                raise ValueError("Duplicate container GUID")
            ids.add(cid)
            check_container(c, seen)
            slot = c["InstalledSlotIndex"]
            if slot >= 0:
                if slot in slots or (slot > 0 and "InstalledBoxItem" not in c):
                    raise ValueError("Invalid/duplicate installed stash slot")
                slots.add(slot)
            elif "InstalledBoxItem" in c:
                loc = c["InstalledBoxItem"]["Location"]
                tag = loc["EquipmentSlotTag"]["TagName"]
                if loc["LocationType"] != 2 or tag in equipment or tag not in registered:
                    raise ValueError("Invalid/duplicate equipment slot")
                equipment.add(tag)
        main = next(c for c in data["StashContainers"] if c["ContainerGUID"] == data["MainStashContainerGUID"])
        if main["InstalledSlotIndex"] != 0:
            raise ValueError("Main stash not in slot zero")
    for c in outputs[FIXTURES / "ContainerLayoutSamples.json"]:
        check_container(c, set())


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--check", action="store_true", help="Validate generated data and compare files without writing")
    args = parser.parse_args()
    outputs = build_outputs()
    validate(outputs)
    for path, data in outputs.items():
        text = json.dumps(data, ensure_ascii=False, indent=2) + "\n"
        if args.check:
            if not path.is_file() or read(path) != data:
                raise ValueError("Generated output is missing or differs: " + str(path.relative_to(ROOT)))
        else:
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_text(text, encoding="utf-8", newline="\n")
    layouts = outputs[ROOT / "DT_ContainerLayout.json"]
    active = outputs[FIXTURES / "LoginResponse.json"]["StashContainers"]
    print(f"PASS: {len(layouts)} layouts, {len(outputs[FIXTURES / 'DT_ItemDefinition.ContainerTest.json'])} item definitions, {len(outputs)} JSON files")
    print(f"Default login: {len(active)} containers, {sum(c['InstalledSlotIndex'] >= 0 for c in active)} visible stash buttons")


if __name__ == "__main__":
    main()
