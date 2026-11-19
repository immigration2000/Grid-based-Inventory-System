#if WITH_DEV_AUTOMATION_TESTS

#include "Misc/AutomationTest.h"
#include "Components/ItemManagerComponent.h"
#include "Data/JsonHelper.h"
#include "Dom/JsonObject.h"
#include "JsonObjectConverter.h"
#include "Tests/InventoryTestTypes.h"

namespace
{
FGameplayTag T(const TCHAR* Name) { return FGameplayTag::RequestGameplayTag(FName(Name)); }

struct FInventoryFixture
{
	UItemManagerComponent* Manager = NewObject<UItemManagerComponent>();
	UDataTable* Definitions = NewObject<UDataTable>();
	UDataTable* Layouts = NewObject<UDataTable>();
	UInventoryTestChangeCounter* Counter = NewObject<UInventoryTestChangeCounter>();
	FGuid Main = FGuid::NewGuid();
	FGuid Other = FGuid::NewGuid();

	FInventoryFixture()
	{
		Definitions->RowStruct = FItemDefinitionRow::StaticStruct();
		Layouts->RowStruct = FInventoryTestLayout::StaticStruct();
		for (FName Name : {FName(TEXT("TestGrid")), FName(TEXT("Backpack_Bag")), FName(TEXT("SafeBox_Test")), FName(TEXT("CardHolder_Test"))})
		{
			FInventoryTestLayout Layout;
			Layout.Grids.AddDefaulted();
			Layouts->AddRow(Name, Layout);
		}
		Definition(TEXT("Helmet"), TEXT("Item.Category.Equipment.Helmet"), FIntPoint(2, 2));
		Definition(TEXT("Armor"), TEXT("Item.Category.Equipment.Armor"), FIntPoint(2, 3));
		Definition(TEXT("Rifle"), TEXT("Item.Category.Weapon.Rifle"), FIntPoint(3, 1));
		Definition(TEXT("Pistol"), TEXT("Item.Category.Weapon.Pistol"), FIntPoint(2, 1));
		Definition(TEXT("Bag"), TEXT("Item.Category.Container.Backpack"), FIntPoint(1, 2));
		Definition(TEXT("Small"), TEXT("Item.Category.Material.Tool"), FIntPoint(1, 1));
		Definition(TEXT("Ammo"), TEXT("Item.Category.Ammo"), FIntPoint(1, 1), 60);
		Definition(TEXT("Test_Container_SafeBox_Test"), TEXT("Item.Category.Container.SecureCase"), FIntPoint(1, 1));
		Definition(TEXT("Test_Container_CardHolder_Test"), TEXT("Item.Category.Container.SecureCase"), FIntPoint(1, 1));
		Manager->OnInventoryChanged.AddDynamic(Counter, &UInventoryTestChangeCounter::Changed);
		FStashData MainData;
		MainData.ContainerGUID = Main;
		MainData.LayoutRowName = TEXT("TestGrid");
		FStashData Extra;
		Extra.ContainerGUID = Other;
		Extra.LayoutRowName = TEXT("TestGrid");
		Extra.StorageTag = T(TEXT("Storage.Pocket"));
		FName Reason;
		check(Manager->Func_InitStashContainers(MainData, {Extra}, {}, Definitions, Layouts, Reason));
		Counter->Count = 0;
	}

	void Definition(FName Name, const TCHAR* Category, FIntPoint Size, int32 Stack = 1)
	{
		FItemDefinitionRow Row;
		Row.CategoryTag = T(Category);
		Row.ItemSize = Size;
		Row.MaxStack = Stack;
		Definitions->AddRow(Name, Row);
	}

	FInventoryItem Add(FName ID, FIntPoint Position, FGuid Container = FGuid())
	{
		FInventoryItem Item;
		Item.ItemGUID = FGuid::NewGuid();
		Item.ItemDefinitionID = ID;
		Item.Quantity = 1;
		const FAddItemResult Result = Manager->Func_AddItemToContainer(Container.IsValid() ? Container : Main, Item, false, 0, Position);
		check(Result.bIsSuccess);
		return Result.PlacedItem;
	}

	FItemLocation Grid(FGuid Container, FIntPoint Position, bool Rotated = false) const
	{
		FItemLocation Loc;
		Loc.LocationType = EItemLocationType::Grid;
		Loc.ContainerGUID = Container;
		Loc.GridIndex = 0;
		Loc.CellPosition = Position;
		Loc.bRotated = Rotated;
		return Loc;
	}

	FItemLocation Slot(const TCHAR* Name) const
	{
		FItemLocation Loc;
		Loc.LocationType = EItemLocationType::EquipmentSlot;
		Loc.EquipmentSlotTag = T(Name);
		return Loc;
	}

	FStashData Get(FGuid ID) const
	{
		FStashData Data;
		check(Manager->Func_GetStashContainer(ID, Data));
		return Data;
	}
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInventoryGridDropTest, "GridInventory.Inventory.GridDrop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInventoryGridDropTest::RunTest(const FString&)
{
	FInventoryFixture F;
	const FInventoryItem Rifle = F.Add(TEXT("Rifle"), FIntPoint(0, 0));
	F.Add(TEXT("Small"), FIntPoint(1, 1));
	F.Counter->Count = 0;
	FAddItemResult Result = F.Manager->Func_DropItem(Rifle, F.Grid(F.Main, FIntPoint(1, 1), true));
	TestFalse(TEXT("Occupied placement fails"), Result.bIsSuccess);
	TestEqual(TEXT("Failed drop emits no change"), F.Counter->Count, 0);
	TestEqual(TEXT("Source position survives failure"), F.Get(F.Main).Items[0].Location.CellPosition, FIntPoint(0, 0));
	Result = F.Manager->Func_DropItem(Rifle, F.Grid(F.Main, FIntPoint(3, 0), true));
	TestTrue(TEXT("Same-container rotation succeeds"), Result.bIsSuccess);
	TestTrue(TEXT("Rotation committed"), Result.PlacedItem.Location.bRotated);
	TestEqual(TEXT("Exactly one successful change"), F.Counter->Count, 1);
	TestEqual(TEXT("Old drag snapshot is rejected"), F.Manager->Func_DropItem(Rifle, F.Grid(F.Other, FIntPoint(0, 0))).FailureReason, FName(TEXT("StaleDragSource")));
	Result = F.Manager->Func_DropItem(Result.PlacedItem, F.Grid(F.Other, FIntPoint(0, 0)));
	TestTrue(TEXT("Cross-container drop succeeds"), Result.bIsSuccess);
	TestEqual(TEXT("Other item stays in source"), F.Get(F.Main).Items.Num(), 1);
	TestEqual(TEXT("Target owns exactly one item"), F.Get(F.Other).Items.Num(), 1);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInventoryEquipmentDropTest, "GridInventory.Inventory.EquipmentDrop",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInventoryEquipmentDropTest::RunTest(const FString&)
{
	FInventoryFixture F;
	const FInventoryItem Helmet = F.Add(TEXT("Helmet"), FIntPoint(0, 0));
	const FInventoryItem Another = F.Add(TEXT("Helmet"), FIntPoint(2, 0));
	F.Counter->Count = 0;
	TestFalse(TEXT("Helmet cannot enter armor slot"), F.Manager->Func_DropItem(Helmet, F.Slot(TEXT("Slot.Armor"))).bIsSuccess);
	const FAddItemResult Equipped = F.Manager->Func_DropItem(Helmet, F.Slot(TEXT("Slot.Helmet")));
	TestTrue(TEXT("Helmet equips"), Equipped.bIsSuccess);
	TestEqual(TEXT("One equip notification"), F.Counter->Count, 1);
	TestEqual(TEXT("Item removed from grid"), F.Get(F.Main).Items.Num(), 1);
	TestFalse(TEXT("Occupied equipment slot is not overwritten"), F.Manager->Func_DropItem(Another, F.Slot(TEXT("Slot.Helmet"))).bIsSuccess);
	TestFalse(TEXT("Equipped GUID cannot be duplicated via add"), F.Manager->Func_AddItemToContainer(F.Other, Equipped.PlacedItem, false, 0, FIntPoint(0, 0)).bIsSuccess);
	TestFalse(TEXT("Blocked unequip preserves equipment"), F.Manager->Func_DropItem(Equipped.PlacedItem, F.Grid(F.Main, FIntPoint(2, 0))).bIsSuccess);
	FInventoryItem StillEquipped;
	TestTrue(TEXT("Helmet remains equipped"), F.Manager->Func_GetEquippedItem(T(TEXT("Slot.Helmet")), StillEquipped));
	TestTrue(TEXT("Unequip to chosen grid cell"), F.Manager->Func_DropItem(StillEquipped, F.Grid(F.Other, FIntPoint(2, 2))).bIsSuccess);
	TestFalse(TEXT("Equipment slot now empty"), F.Manager->Func_GetEquippedItem(T(TEXT("Slot.Helmet")), StillEquipped));
	const FInventoryItem Rifle = F.Add(TEXT("Rifle"), FIntPoint(0, 3));
	FAddItemResult R = F.Manager->Func_DropItem(Rifle, F.Slot(TEXT("Slot.Primary01")));
	TestTrue(TEXT("Rifle equips primary"), R.bIsSuccess);
	R = F.Manager->Func_DropItem(R.PlacedItem, F.Slot(TEXT("Slot.Primary02")));
	TestTrue(TEXT("Equipped item moves to empty compatible slot"), R.bIsSuccess);
	TestFalse(TEXT("Rifle cannot enter sidearm slot"), F.Manager->Func_DropItem(R.PlacedItem, F.Slot(TEXT("Slot.Sidearm"))).bIsSuccess);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInventoryStorageDropTest, "GridInventory.Inventory.StorageEquipment",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInventoryStorageDropTest::RunTest(const FString&)
{
	FInventoryFixture F;
	const FInventoryItem Bag = F.Add(TEXT("Bag"), FIntPoint(0, 0));
	F.Counter->Count = 0;
	FAddItemResult Equipped = F.Manager->Func_DropItem(Bag, F.Slot(TEXT("Slot.Backpack")));
	TestTrue(TEXT("Bag equips with layout lookup"), Equipped.bIsSuccess);
	TestEqual(TEXT("Container equipment broadcasts once"), F.Counter->Count, 1);
	const FInventoryItem Inside = F.Add(TEXT("Small"), FIntPoint(0, 0), Bag.ItemGUID);
	TestFalse(TEXT("Bag cannot contain itself"), F.Manager->Func_DropItem(Equipped.PlacedItem, F.Grid(Bag.ItemGUID, FIntPoint(0, 2))).bIsSuccess);
	TestTrue(TEXT("Bag returns to stash"), F.Manager->Func_DropItem(Equipped.PlacedItem, F.Grid(F.Main, FIntPoint(1, 1))).bIsSuccess);
	TestEqual(TEXT("Contents survive unequip"), F.Get(Bag.ItemGUID).Items[0].ItemGUID, Inside.ItemGUID);
	FInventoryItem Restored = F.Get(F.Main).Items[0];
	TestTrue(TEXT("Same bag can be re-equipped"), F.Manager->Func_DropItem(Restored, F.Slot(TEXT("Slot.Backpack"))).bIsSuccess);
	FName Reason;
	const FInventoryItem Small = F.Add(TEXT("Small"), FIntPoint(3, 3));
	TestFalse(TEXT("Legacy container API cannot equip a tool"), F.Manager->Func_EquipContainerItem(F.Main, Small.ItemGUID,
		TEXT("Backpack_Bag"), T(TEXT("Storage.Backpack")), T(TEXT("Slot.ChestRig")), Reason));
	const FInventoryItem Safe = F.Add(TEXT("Test_Container_SafeBox_Test"), FIntPoint(2, 2));
	TestFalse(TEXT("Safe box cannot equip as a key holder"), F.Manager->Func_DropItem(Safe, F.Slot(TEXT("Slot.KeyHolder"))).bIsSuccess);
	TestTrue(TEXT("Safe box equips its own slot"), F.Manager->Func_DropItem(Safe, F.Slot(TEXT("Slot.SafeBox"))).bIsSuccess);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInventorySnapshotTest, "GridInventory.Inventory.SnapshotAndLoad",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInventorySnapshotTest::RunTest(const FString&)
{
	FInventoryFixture F;
	const FInventoryItem Helmet = F.Add(TEXT("Helmet"), FIntPoint(0, 0));
	TestTrue(TEXT("Prepare equipment"), F.Manager->Func_DropItem(Helmet, F.Slot(TEXT("Slot.Helmet"))).bIsSuccess);
	FPlayerData Saved;
	Saved.UserID = TEXT("equipment-test");
	Saved.Level = 1;
	TestTrue(TEXT("Write player snapshot"), F.Manager->Func_WriteInventoryToPlayerData(Saved));
	TestEqual(TEXT("Equipment in snapshot"), Saved.EquippedItems.Num(), 1);
	TestEqual(TEXT("Legacy array cleared"), Saved.StashItems.Num(), 0);
	FPlayerData Bad = Saved;
	Bad.EquippedItems[0].Location.EquipmentSlotTag = T(TEXT("Slot.Armor"));
	F.Counter->Count = 0;
	FName Reason;
	TestFalse(TEXT("Bad equipment rejects whole load"), F.Manager->Func_InitStashFromPlayerData(Bad, F.Definitions, F.Layouts, Reason));
	FInventoryItem Item;
	TestTrue(TEXT("Old equipment survives failed load"), F.Manager->Func_GetEquippedItem(T(TEXT("Slot.Helmet")), Item));
	TestEqual(TEXT("No failed-load notification"), F.Counter->Count, 0);
	const TSharedRef<FJsonObject> Json = MakeShared<FJsonObject>();
	Json->SetStringField(TEXT("UserID"), Saved.UserID);
	Json->SetNumberField(TEXT("Level"), Saved.Level);
	Json->SetStringField(TEXT("MainStashContainerGUID"), Saved.MainStashContainerGUID.ToString(EGuidFormats::DigitsWithHyphens));
	TArray<TSharedPtr<FJsonValue>> Containers;
	for (const FStashData& C : Saved.StashContainers) Containers.Add(MakeShared<FJsonValueObject>(FJsonObjectConverter::UStructToJsonObject(C)));
	Json->SetArrayField(TEXT("StashContainers"), Containers);
	TArray<TSharedPtr<FJsonValue>> Equipment;
	for (const FInventoryItem& I : Saved.EquippedItems) Equipment.Add(MakeShared<FJsonValueObject>(FJsonObjectConverter::UStructToJsonObject(I)));
	Json->SetArrayField(TEXT("EquippedItems"), Equipment);
	FPlayerData Parsed;
	TestTrue(TEXT("JSON parser preserves equipment"), UJsonHelper::MakeLoginResultFromJson(Json, Parsed));
	TestEqual(TEXT("Parsed equipment count"), Parsed.EquippedItems.Num(), 1);
	TestTrue(TEXT("Snapshot reload succeeds"), F.Manager->Func_InitStashFromPlayerData(Parsed, F.Definitions, F.Layouts, Reason));
	TestEqual(TEXT("One complete-load notification"), F.Counter->Count, 1);
	TestTrue(TEXT("Equipment GUID retained"), F.Manager->Func_GetEquippedItem(T(TEXT("Slot.Helmet")), Item));
	TestEqual(TEXT("Same item after round trip"), Item.ItemGUID, Helmet.ItemGUID);
	Json->SetStringField(TEXT("EquippedItems"), TEXT("invalid array"));
	TestFalse(TEXT("Malformed equipment JSON rejected"), UJsonHelper::MakeLoginResultFromJson(Json, Parsed));
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FInventoryDropGeometryTest, "GridInventory.Inventory.DropGeometry",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FInventoryDropGeometryTest::RunTest(const FString&)
{
	FIntPoint Cell;
	TestTrue(TEXT("Grab offset preserved"), UItemManagerComponent::Func_GetDropCellPosition(FVector2D(125, 75), FVector2D(.5, .5), 50, FIntPoint(2, 1), FIntPoint(4, 4), false, Cell));
	TestEqual(TEXT("Expected top-left cell"), Cell, FIntPoint(2, 1));
	TestFalse(TEXT("Overflow rejected instead of clamped"), UItemManagerComponent::Func_GetDropCellPosition(FVector2D(190, 75), FVector2D(.1, .5), 50, FIntPoint(2, 1), FIntPoint(4, 4), false, Cell));
	TestEqual(TEXT("Failure clears output"), Cell, FIntPoint(-1, -1));
	TestFalse(TEXT("Zero cell size rejected"), UItemManagerComponent::Func_GetDropCellPosition(FVector2D(10, 10), FVector2D(0, 0), 0, FIntPoint(1, 1), FIntPoint(4, 4), false, Cell));
	TestFalse(TEXT("Outside pointer rejected"), UItemManagerComponent::Func_GetDropCellPosition(FVector2D(-1, 0), FVector2D(0, 0), 50, FIntPoint(1, 1), FIntPoint(4, 4), false, Cell));
	TestTrue(TEXT("Rotated size fits"), UItemManagerComponent::Func_GetDropCellPosition(FVector2D(175, 25), FVector2D(.5, .5), 50, FIntPoint(3, 1), FIntPoint(4, 4), true, Cell));
	return true;
}

#endif
