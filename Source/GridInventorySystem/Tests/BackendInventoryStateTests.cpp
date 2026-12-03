#if WITH_DEV_AUTOMATION_TESTS
#include "Misc/AutomationTest.h"
#include "Components/ItemManagerComponent.h"
#include "Tests/InventoryTestTypes.h"

namespace BackendStateTests
{
struct FFixture
{
    UItemManagerComponent* Manager = NewObject<UItemManagerComponent>();
    UInventoryTestChangeCounter* Counter = NewObject<UInventoryTestChangeCounter>();
    FBackendInventorySnapshot State;
    FGuid Main = FGuid::NewGuid(), Bag = FGuid::NewGuid(), BagContainer = FGuid::NewGuid();
    FGuid Ammo = FGuid::NewGuid(), Helmet = FGuid::NewGuid();
    FFixture()
    {
        State.SchemaVersion = 1; State.DefinitionVersion = TEXT("sha256:test-definition");
        State.RulesVersion = TEXT("test-rules"); State.InventoryScope = TEXT("persistent:self");
        State.Revision = TEXT("9007199254740993");
        auto& Root = State.Containers.AddDefaulted_GetRef();
        Root.ContainerId = Main; Root.LayoutId = TEXT("main"); Root.StorageTag = TEXT("Storage.Stash.Main");
        Root.Level = 3; Root.bIsAccessible = true;
        auto& RootGrid = Root.Grids.AddDefaulted_GetRef(); RootGrid.Width = 20; RootGrid.Height = 20;
        auto& Inner = State.Containers.AddDefaulted_GetRef();
        Inner.ContainerId = BagContainer; Inner.OwnerItemId = Bag; Inner.LayoutId = TEXT("bag");
        Inner.StorageTag = TEXT("Storage.Backpack"); Inner.bIsAccessible = false;
        auto& InnerGrid = Inner.Grids.AddDefaulted_GetRef(); InnerGrid.Width = 4; InnerGrid.Height = 4;
        AddItem(Bag, Main, TEXT("bag-definition"), 0);
        AddItem(Helmet, Main, TEXT("helmet-definition"), 5);
        AddItem(Ammo, BagContainer, TEXT("ammo-definition"), 0);
        State.Items.Last().Quantity = 10;
        auto& HelmetSlot = State.Slots.AddDefaulted_GetRef(); HelmetSlot.SlotTag = TEXT("Slot.Helmet");
        auto& BagSlot = State.Slots.AddDefaulted_GetRef(); BagSlot.SlotTag = TEXT("Slot.Backpack");
        Manager->OnBackendInventoryChanged.AddDynamic(Counter, &UInventoryTestChangeCounter::Changed);
    }
    void AddItem(FGuid Id, FGuid Container, const TCHAR* Definition, int32 X)
    {
        auto& Item = State.Items.AddDefaulted_GetRef();
        Item.ItemId = Id; Item.DefinitionId = Definition; Item.Quantity = 1;
        Item.Location.Type = EBackendInventoryLocationType::Grid;
        Item.Location.ContainerId = Container; Item.Location.GridIndex = 0;
        Item.Location.CellPosition = FIntPoint(X, 0);
    }
    FBackendInventoryDelta Delta()
    {
        FBackendInventoryDelta Result; Result.TransactionId = FGuid::NewGuid();
        auto& Change = Result.ScopeChanges.AddDefaulted_GetRef();
        const auto Current = Manager->Func_GetBackendSnapshot();
        Change.ScopeId = State.InventoryScope; Change.BaseRevision = Current.Revision;
        Change.NewRevision = LexToString(FCString::Atoi64(*Current.Revision) + 1);
        return Result;
    }
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBackendSnapshotStateTest, "GridInventory.BackendState.SnapshotAndQueries",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBackendSnapshotStateTest::RunTest(const FString&)
{
    BackendStateTests::FFixture F; FName Reason;
    if (!TestTrue(TEXT("Load server-shaped snapshot"), F.Manager->Func_LoadBackendSnapshot(F.State, Reason))) return false;
    TestEqual(TEXT("One change notification"), F.Counter->Count, 1);
    TestEqual(TEXT("No floating point revision loss"), F.Manager->Func_GetBackendSnapshot().Revision, FString(TEXT("9007199254740993")));
    TestEqual(TEXT("Preserve server container level"), F.Manager->Func_GetBackendContainers(false)[0].Level, 3);
    TestEqual(TEXT("Root inventory query"), F.Manager->Func_GetBackendContainerItems(F.Main).Num(), 2);
    TestEqual(TEXT("Stored bag contents remain queryable"), F.Manager->Func_GetBackendContainerItems(F.BagContainer, 0).Num(), 1);
    TestEqual(TEXT("Accessibility is independent of contents"), F.Manager->Func_GetBackendContainers(true).Num(), 1);
    FBackendInventoryContainer Bag;
    TestTrue(TEXT("Container ID differs from owning item ID"), F.Manager->Func_GetBackendContainer(F.BagContainer, Bag) && Bag.OwnerItemId == F.Bag && Bag.ContainerId != F.Bag);
    FBackendInventorySlot Slot;
    TestTrue(TEXT("Empty known slot differs from missing slot"), F.Manager->Func_GetBackendSlot(TEXT("Slot.Helmet"), Slot) && !Slot.ItemId.IsValid());
    TestFalse(TEXT("Missing slot"), F.Manager->Func_GetBackendSlot(TEXT("Slot.Unknown"), Slot));
    FBackendInventoryItem Item;
    TestFalse(TEXT("Empty slot has no item"), F.Manager->Func_GetBackendEquippedItem(TEXT("Slot.Helmet"), Item));
    TestTrue(TEXT("Item lookup"), F.Manager->Func_GetBackendItem(F.Ammo, Item) && Item.Quantity == 10);
    TestTrue(TEXT("Invalid grid query is empty"), F.Manager->Func_GetBackendContainerItems(F.Main, 9).IsEmpty());
    FPlayerData Legacy;
    TestFalse(TEXT("No legacy snapshot projection"), F.Manager->Func_WriteInventoryToPlayerData(Legacy));
    const auto Drop = F.Manager->Func_DropItem(FInventoryItem{}, FItemLocation{});
    TestEqual(TEXT("Legacy local mutation cannot touch backend state"), Drop.FailureReason, FName(TEXT("BackendCommandsRequired")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBackendInvalidSnapshotTest, "GridInventory.BackendState.InvalidSnapshotIsAtomic",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBackendInvalidSnapshotTest::RunTest(const FString&)
{
    BackendStateTests::FFixture F; FName Reason;
    if (!F.Manager->Func_LoadBackendSnapshot(F.State, Reason)) return false;
    auto Bad = F.State; const auto Duplicate = Bad.Items[0]; Bad.Items.Add(Duplicate);
    TestFalse(TEXT("Duplicate item rejected"), F.Manager->Func_LoadBackendSnapshot(Bad, Reason));
    Bad = F.State; Bad.Containers[1].OwnerItemId = FGuid::NewGuid();
    TestFalse(TEXT("Dangling owner rejected"), F.Manager->Func_LoadBackendSnapshot(Bad, Reason));
    Bad = F.State; Bad.Items[0].Location.ContainerId = F.BagContainer;
    TestFalse(TEXT("Ownership cycle rejected"), F.Manager->Func_LoadBackendSnapshot(Bad, Reason));
    Bad = F.State; Bad.Slots[0].ItemId = F.Helmet;
    TestFalse(TEXT("Slot/location disagreement rejected"), F.Manager->Func_LoadBackendSnapshot(Bad, Reason));
    Bad = F.State; Bad.Revision = TEXT("9223372036854775808");
    TestFalse(TEXT("Revision overflow rejected"), F.Manager->Func_LoadBackendSnapshot(Bad, Reason));
    Bad = F.State; Bad.Revision = TEXT("9007199254740992");
    TestFalse(TEXT("Stale snapshot rejected"), F.Manager->Func_LoadBackendSnapshot(Bad, Reason));
    TestEqual(TEXT("Rejected loads preserve inventory"), F.Manager->Func_GetBackendSnapshot().Items.Num(), 3);
    TestEqual(TEXT("Rejected loads do not notify UI"), F.Counter->Count, 1);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBackendDeltaReplayTest, "GridInventory.BackendState.AtomicEquipAndReplay",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBackendDeltaReplayTest::RunTest(const FString&)
{
    BackendStateTests::FFixture F; FName Reason;
    if (!F.Manager->Func_LoadBackendSnapshot(F.State, Reason)) return false;
    auto Delta = F.Delta(); auto& Change = Delta.ScopeChanges[0];
    FBackendInventoryItem Bag; F.Manager->Func_GetBackendItem(F.Bag, Bag);
    Bag.Location = FBackendInventoryLocation{}; Bag.Location.Type = EBackendInventoryLocationType::EquipmentSlot;
    Bag.Location.SlotTag = TEXT("Slot.Backpack"); Change.UpdatedItems.Add(Bag);
    FBackendInventoryContainer Container; F.Manager->Func_GetBackendContainer(F.BagContainer, Container);
    Container.bIsAccessible = true; Change.ContainerChanges.Add(Container);
    FBackendInventorySlot Slot; Slot.SlotTag = TEXT("Slot.Backpack"); Slot.ItemId = F.Bag; Change.SlotChanges.Add(Slot);
    TestTrue(TEXT("Equipment, container access and slot apply together"), F.Manager->Func_ApplyBackendDelta(Delta, Reason) == EBackendInventoryDeltaApplyResult::Applied);
    TestEqual(TEXT("Revision advanced exactly once"), F.Manager->Func_GetBackendSnapshot().Revision, FString(TEXT("9007199254740994")));
    TestTrue(TEXT("Equipped bag found by slot"), F.Manager->Func_GetBackendEquippedItem(TEXT("Slot.Backpack"), Bag) && Bag.ItemId == F.Bag);
    TestEqual(TEXT("Bag access updated"), F.Manager->Func_GetBackendContainers(true).Num(), 2);
    TestTrue(TEXT("Retry delta ignored"), F.Manager->Func_ApplyBackendDelta(Delta, Reason) == EBackendInventoryDeltaApplyResult::AlreadyApplied);
    TestEqual(TEXT("Retry does not notify again"), F.Counter->Count, 2);
    Delta.ScopeChanges[0].UpdatedItems[0].Quantity = 2;
    TestTrue(TEXT("Same transaction with different data rejected"), F.Manager->Func_ApplyBackendDelta(Delta, Reason) == EBackendInventoryDeltaApplyResult::Rejected);
    TestEqual(TEXT("Payload mismatch leaves revision unchanged"), F.Manager->Func_GetBackendSnapshot().Revision, FString(TEXT("9007199254740994")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBackendDeltaRollbackTest, "GridInventory.BackendState.InvalidDeltaAndResync",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBackendDeltaRollbackTest::RunTest(const FString&)
{
    BackendStateTests::FFixture F; FName Reason;
    if (!F.Manager->Func_LoadBackendSnapshot(F.State, Reason)) return false;
    auto Bad = F.Delta(); Bad.ScopeChanges[0].RemovedItemIds.Add(F.Helmet);
    FBackendInventorySlot Slot; Slot.SlotTag = TEXT("Slot.Helmet"); Slot.ItemId = F.Helmet;
    Bad.ScopeChanges[0].SlotChanges.Add(Slot);
    TestTrue(TEXT("Partially invalid transaction requests resnapshot"), F.Manager->Func_ApplyBackendDelta(Bad, Reason) == EBackendInventoryDeltaApplyResult::RequiresSnapshot);
    FBackendInventoryItem Helmet;
    TestTrue(TEXT("Removal rolled back with invalid slot"), F.Manager->Func_GetBackendItem(F.Helmet, Helmet));
    TestEqual(TEXT("Revision preserved"), F.Manager->Func_GetBackendSnapshot().Revision, F.State.Revision);
    TestEqual(TEXT("No change notification for rejected delta"), F.Counter->Count, 1);
    TestTrue(TEXT("Refresh flag set"), F.Manager->Func_IsBackendSnapshotRequired());
    auto Valid = F.Delta();
    TestTrue(TEXT("Further deltas wait for snapshot"), F.Manager->Func_ApplyBackendDelta(Valid, Reason) == EBackendInventoryDeltaApplyResult::RequiresSnapshot);
    TestTrue(TEXT("Snapshot reload recovers"), F.Manager->Func_LoadBackendSnapshot(F.State, Reason));
    Valid.ScopeChanges[0].BaseRevision = TEXT("1"); Valid.ScopeChanges[0].NewRevision = TEXT("2");
    TestTrue(TEXT("Revision gap does not guess state"), F.Manager->Func_ApplyBackendDelta(Valid, Reason) == EBackendInventoryDeltaApplyResult::RequiresSnapshot);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBackendSplitMergeTest, "GridInventory.BackendState.SplitMergeAndClear",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBackendSplitMergeTest::RunTest(const FString&)
{
    BackendStateTests::FFixture F; FName Reason;
    if (!F.Manager->Func_LoadBackendSnapshot(F.State, Reason)) return false;
    auto Split = F.Delta(); FBackendInventoryItem Ammo; F.Manager->Func_GetBackendItem(F.Ammo, Ammo);
    Ammo.Quantity = 6; Split.ScopeChanges[0].UpdatedItems.Add(Ammo);
    auto New = Ammo; New.ItemId = FGuid::NewGuid(); New.Quantity = 4; New.Location.CellPosition = FIntPoint(1, 0);
    Split.ScopeChanges[0].AddedItems.Add(New);
    TestTrue(TEXT("Split applies addition with source update"), F.Manager->Func_ApplyBackendDelta(Split, Reason) == EBackendInventoryDeltaApplyResult::Applied);
    TestEqual(TEXT("Two stacks inside bag"), F.Manager->Func_GetBackendContainerItems(F.BagContainer).Num(), 2);
    auto Merge = F.Delta(); Ammo.Quantity = 10;
    Merge.ScopeChanges[0].UpdatedItems.Add(Ammo); Merge.ScopeChanges[0].RemovedItemIds.Add(New.ItemId);
    TestTrue(TEXT("Merge removes source and updates destination"), F.Manager->Func_ApplyBackendDelta(Merge, Reason) == EBackendInventoryDeltaApplyResult::Applied);
    TestFalse(TEXT("Removed item no longer in index"), F.Manager->Func_GetBackendItem(New.ItemId, New));
    TestEqual(TEXT("One stack after merge"), F.Manager->Func_GetBackendContainerItems(F.BagContainer).Num(), 1);
    F.Manager->Func_ClearInventory();
    TestFalse(TEXT("Common logout reset clears backend state"), F.Manager->Func_HasBackendSnapshot());
    TestTrue(TEXT("No stale item indexes"), F.Manager->Func_GetBackendContainers(false).IsEmpty());
    auto OtherAccount = F.State; OtherAccount.Revision = TEXT("1");
    TestTrue(TEXT("New account may start at a lower revision after reset"), F.Manager->Func_LoadBackendSnapshot(OtherAccount, Reason));
    return true;
}
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FBackendNoOpTest, "GridInventory.BackendState.NoOp", EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FBackendNoOpTest::RunTest(const FString&)
{
    BackendStateTests::FFixture F; FName Reason;
    if (!F.Manager->Func_LoadBackendSnapshot(F.State, Reason)) return false;
    auto Delta = F.Delta(); Delta.ScopeChanges[0].NewRevision = Delta.ScopeChanges[0].BaseRevision;
    TestTrue(TEXT("Server no-op succeeds without advancing revision"), F.Manager->Func_ApplyBackendDelta(Delta, Reason) == EBackendInventoryDeltaApplyResult::Applied);
    TestEqual(TEXT("No UI rebuild for unchanged state"), F.Counter->Count, 1);
    TestEqual(TEXT("No-op retains revision"), F.Manager->Func_GetBackendSnapshot().Revision, F.State.Revision);
    TestTrue(TEXT("No-op replay is recognized"), F.Manager->Func_ApplyBackendDelta(Delta, Reason) == EBackendInventoryDeltaApplyResult::AlreadyApplied);
    return true;
}
#endif
