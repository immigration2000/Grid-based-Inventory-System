#include "Components/ItemManagerComponent.h"
#include "JsonObjectConverter.h"
#include "Misc/SecureHash.h"

namespace BackendInventoryState
{
bool Revision(const FString& Text, int64& Value)
{
    if (Text.IsEmpty() || Text.Len() > 19 || Text[0] == '0') return false;
    int64 Parsed = 0;
    for (TCHAR C : Text)
    {
        if (C < '0' || C > '9') return false;
        const int64 Digit = C - '0';
        if (Parsed > (MAX_int64 - Digit) / 10) return false;
        Parsed = Parsed * 10 + Digit;
    }
    Value = Parsed;
    return Value > 0;
}

bool Validate(const FBackendInventorySnapshot& State, FName& Reason)
{
    auto Fail = [&Reason](const TCHAR* Error) { Reason = FName(Error); return false; };
    int64 Version = 0;
    if (State.SchemaVersion != 1 || State.DefinitionVersion.IsEmpty() || State.RulesVersion.IsEmpty()
        || State.InventoryScope.IsEmpty() || !Revision(State.Revision, Version)) return Fail(TEXT("InvalidSnapshotMetadata"));

    TMap<FGuid, const FBackendInventoryItem*> Items;
    TMap<FGuid, const FBackendInventoryContainer*> Containers;
    TSet<FGuid> Owners;
    TMap<FString, FGuid> Slots;
    for (const auto& Item : State.Items)
    {
        if (!Item.ItemId.IsValid() || Items.Contains(Item.ItemId) || Item.DefinitionId.IsEmpty()
            || Item.Quantity <= 0 || !FMath::IsFinite(Item.MaxDurability) || Item.MaxDurability < 0
            || !FMath::IsFinite(Item.CurrentDurability) || Item.CurrentDurability < 0
            || Item.CurrentDurability > Item.MaxDurability) return Fail(TEXT("InvalidSnapshotItem"));
        Items.Add(Item.ItemId, &Item);
    }
    for (const auto& Container : State.Containers)
    {
        if (!Container.ContainerId.IsValid() || Containers.Contains(Container.ContainerId)
            || Container.LayoutId.IsEmpty() || Container.StorageTag.IsEmpty() || Container.Level < 0
            || Container.Grids.IsEmpty()) return Fail(TEXT("InvalidSnapshotContainer"));
        for (const auto& Grid : Container.Grids)
            if (Grid.Width <= 0 || Grid.Height <= 0) return Fail(TEXT("InvalidSnapshotGrid"));
        if (Container.OwnerItemId.IsValid())
        {
            if (!Items.Contains(Container.OwnerItemId) || Owners.Contains(Container.OwnerItemId))
                return Fail(TEXT("InvalidContainerOwner"));
            Owners.Add(Container.OwnerItemId);
        }
        Containers.Add(Container.ContainerId, &Container);
    }
    TSet<FGuid> SlottedItems;
    for (const auto& Slot : State.Slots)
    {
        if (Slot.SlotTag.IsEmpty() || Slots.Contains(Slot.SlotTag)) return Fail(TEXT("InvalidSnapshotSlot"));
        Slots.Add(Slot.SlotTag, Slot.ItemId);
        if (Slot.ItemId.IsValid())
        {
            const auto* Found = Items.Find(Slot.ItemId);
            if (!Found || SlottedItems.Contains(Slot.ItemId)
                || (*Found)->Location.Type != EBackendInventoryLocationType::EquipmentSlot
                || (*Found)->Location.SlotTag != Slot.SlotTag) return Fail(TEXT("SlotItemMismatch"));
            SlottedItems.Add(Slot.ItemId);
        }
    }
    for (const auto& Item : State.Items)
    {
        const auto& Location = Item.Location;
        if (Location.Type == EBackendInventoryLocationType::Grid)
        {
            const auto* Container = Containers.Find(Location.ContainerId);
            if (!Container || !(*Container)->Grids.IsValidIndex(Location.GridIndex)
                || !Location.bHasCellPosition || !Location.SlotTag.IsEmpty()) return Fail(TEXT("InvalidGridLocation"));
            const auto& Grid = (*Container)->Grids[Location.GridIndex];
            if (Location.CellPosition.X < 0 || Location.CellPosition.Y < 0
                || Location.CellPosition.X >= Grid.Width || Location.CellPosition.Y >= Grid.Height)
                return Fail(TEXT("InvalidGridCell"));
        }
        else if (Location.Type == EBackendInventoryLocationType::EquipmentSlot)
        {
            if (Location.ContainerId.IsValid() || Location.GridIndex != INDEX_NONE || Location.bRotated
                || (Location.bHasCellPosition && Location.CellPosition != FIntPoint::ZeroValue)
                || !SlottedItems.Contains(Item.ItemId)) return Fail(TEXT("InvalidEquipmentLocation"));
        }
        else return Fail(TEXT("InvalidItemLocation"));

        // Follow owning items, not ContainerId == ItemId; nested containers must remain acyclic.
        TSet<FGuid> Seen;
        const FBackendInventoryItem* Current = &Item;
        while (Current->Location.Type == EBackendInventoryLocationType::Grid)
        {
            if (Seen.Contains(Current->ItemId)) return Fail(TEXT("ContainerCycle"));
            Seen.Add(Current->ItemId);
            const auto* Parent = Containers.Find(Current->Location.ContainerId);
            if (!Parent) return Fail(TEXT("ContainerNotFound"));
            if (!(*Parent)->OwnerItemId.IsValid()) break;
            const auto* Owner = Items.Find((*Parent)->OwnerItemId);
            if (!Owner) return Fail(TEXT("InvalidContainerOwner"));
            Current = *Owner;
        }
    }
    Reason = NAME_None;
    return true;
}

FString Fingerprint(const FBackendInventoryDelta& Delta)
{
    // Local replay bookkeeping only. This is not the HTTP request/response codec.
    FString Json;
    if (!FJsonObjectConverter::UStructToJsonObjectString(Delta, Json)) return FString();
    FTCHARToUTF8 Utf8(*Json);
    FSHAHash Hash;
    FSHA1::HashBuffer(Utf8.Get(), Utf8.Length(), Hash.Hash);
    return Hash.ToString();
}
}

void UItemManagerComponent::RebuildBackendIndices()
{
    BackendItemIndices.Reset(); BackendContainerIndices.Reset(); BackendSlotIndices.Reset();
    for (int32 I = 0; I < BackendSnapshot.Items.Num(); ++I) BackendItemIndices.Add(BackendSnapshot.Items[I].ItemId, I);
    for (int32 I = 0; I < BackendSnapshot.Containers.Num(); ++I) BackendContainerIndices.Add(BackendSnapshot.Containers[I].ContainerId, I);
    for (int32 I = 0; I < BackendSnapshot.Slots.Num(); ++I) BackendSlotIndices.Add(BackendSnapshot.Slots[I].SlotTag, I);
}

bool UItemManagerComponent::Func_LoadBackendSnapshot(const FBackendInventorySnapshot& Snapshot, FName& FailureReason)
{
    if (!BackendInventoryState::Validate(Snapshot, FailureReason)) return false;
    if (bHasBackendSnapshot)
    {
        int64 Previous = 0, Incoming = 0;
        BackendInventoryState::Revision(BackendSnapshot.Revision, Previous);
        BackendInventoryState::Revision(Snapshot.Revision, Incoming);
        if (BackendSnapshot.InventoryScope != Snapshot.InventoryScope)
        { FailureReason = TEXT("ClearInventoryBeforeScopeChange"); return false; }
        if (Incoming < Previous) { FailureReason = TEXT("StaleSnapshot"); return false; }
    }
    BackendSnapshot = Snapshot;
    bHasBackendSnapshot = true;
    bBackendSnapshotRequired = false;
    BackendAppliedTransactions.Reset(); BackendTransactionOrder.Reset();
    RebuildBackendIndices();
    // The legacy state is never a second writable copy of a loaded backend inventory.
    StashContainers.Reset(); EquippedItems.Reset(); MainStashContainerGUID.Invalidate();
    StashItemDefinitions = nullptr; StashContainerLayouts = nullptr;
    OnBackendInventoryChanged.Broadcast();
    FailureReason = NAME_None;
    return true;
}

void UItemManagerComponent::Func_ClearBackendInventory()
{
    BackendSnapshot = FBackendInventorySnapshot{};
    bHasBackendSnapshot = false; bBackendSnapshotRequired = false;
    BackendItemIndices.Reset(); BackendContainerIndices.Reset(); BackendSlotIndices.Reset();
    BackendAppliedTransactions.Reset(); BackendTransactionOrder.Reset();
    // Logout/teardown must not rebuild the old account's UI.
}

bool UItemManagerComponent::Func_GetBackendItem(FGuid ItemId, FBackendInventoryItem& Item) const
{
    const int32* Index = BackendItemIndices.Find(ItemId);
    Item = Index ? BackendSnapshot.Items[*Index] : FBackendInventoryItem{};
    return Index != nullptr;
}

bool UItemManagerComponent::Func_GetBackendContainer(FGuid ContainerId, FBackendInventoryContainer& Container) const
{
    const int32* Index = BackendContainerIndices.Find(ContainerId);
    Container = Index ? BackendSnapshot.Containers[*Index] : FBackendInventoryContainer{};
    return Index != nullptr;
}

TArray<FBackendInventoryItem> UItemManagerComponent::Func_GetBackendContainerItems(FGuid ContainerId, int32 GridIndex) const
{
    TArray<FBackendInventoryItem> Result;
    const int32* Index = BackendContainerIndices.Find(ContainerId);
    if (!Index || GridIndex < INDEX_NONE || (GridIndex != INDEX_NONE && !BackendSnapshot.Containers[*Index].Grids.IsValidIndex(GridIndex))) return Result;
    for (const auto& Item : BackendSnapshot.Items)
        if (Item.Location.Type == EBackendInventoryLocationType::Grid && Item.Location.ContainerId == ContainerId
            && (GridIndex == INDEX_NONE || Item.Location.GridIndex == GridIndex)) Result.Add(Item);
    return Result;
}

TArray<FBackendInventoryContainer> UItemManagerComponent::Func_GetBackendContainers(bool bAccessibleOnly) const
{
    TArray<FBackendInventoryContainer> Result;
    for (const auto& Container : BackendSnapshot.Containers)
        if (!bAccessibleOnly || Container.bIsAccessible) Result.Add(Container);
    return Result;
}

bool UItemManagerComponent::Func_GetBackendSlot(const FString& SlotTag, FBackendInventorySlot& Slot) const
{
    const int32* Index = BackendSlotIndices.Find(SlotTag);
    Slot = Index ? BackendSnapshot.Slots[*Index] : FBackendInventorySlot{};
    return Index != nullptr;
}

bool UItemManagerComponent::Func_GetBackendEquippedItem(const FString& SlotTag, FBackendInventoryItem& Item) const
{
    FBackendInventorySlot Slot;
    Item = FBackendInventoryItem{};
    return Func_GetBackendSlot(SlotTag, Slot) && Slot.ItemId.IsValid() && Func_GetBackendItem(Slot.ItemId, Item);
}

EBackendInventoryDeltaApplyResult UItemManagerComponent::RequireBackendSnapshot(FName Reason, FName& FailureReason)
{
    FailureReason = Reason;
    const bool bNotify = !bBackendSnapshotRequired;
    bBackendSnapshotRequired = true;
    if (bNotify) OnBackendSnapshotRequired.Broadcast(Reason);
    return EBackendInventoryDeltaApplyResult::RequiresSnapshot;
}

EBackendInventoryDeltaApplyResult UItemManagerComponent::Func_ApplyBackendDelta(const FBackendInventoryDelta& Delta, FName& FailureReason)
{
    FailureReason = NAME_None;
    if (!bHasBackendSnapshot) return RequireBackendSnapshot(TEXT("SnapshotNotLoaded"), FailureReason);
    if (!Delta.TransactionId.IsValid() || Delta.ScopeChanges.Num() != 1)
    { FailureReason = TEXT("InvalidDeltaEnvelope"); return EBackendInventoryDeltaApplyResult::Rejected; }
    const FString Hash = BackendInventoryState::Fingerprint(Delta);
    if (Hash.IsEmpty()) { FailureReason = TEXT("DeltaFingerprintFailed"); return EBackendInventoryDeltaApplyResult::Rejected; }
    if (const FString* Previous = BackendAppliedTransactions.Find(Delta.TransactionId))
    {
        if (*Previous == Hash) return EBackendInventoryDeltaApplyResult::AlreadyApplied;
        FailureReason = TEXT("TransactionPayloadMismatch");
        return EBackendInventoryDeltaApplyResult::Rejected;
    }
    if (bBackendSnapshotRequired) return RequireBackendSnapshot(TEXT("SnapshotRequired"), FailureReason);
    const auto& Change = Delta.ScopeChanges[0];
    int64 Base = 0, Next = 0;
    if (Change.ScopeId != BackendSnapshot.InventoryScope || Change.BaseRevision != BackendSnapshot.Revision)
        return RequireBackendSnapshot(TEXT("RevisionOrScopeMismatch"), FailureReason);
    const bool bNoOp = Change.NewRevision == Change.BaseRevision && Change.AddedItems.IsEmpty()
        && Change.UpdatedItems.IsEmpty() && Change.RemovedItemIds.IsEmpty() && Change.ContainerChanges.IsEmpty() && Change.SlotChanges.IsEmpty();
    if (!BackendInventoryState::Revision(Change.BaseRevision, Base) || !BackendInventoryState::Revision(Change.NewRevision, Next)
        || (!bNoOp && (Base == MAX_int64 || Next != Base + 1))) return RequireBackendSnapshot(TEXT("InvalidDeltaRevision"), FailureReason);
    FBackendInventorySnapshot Candidate = BackendSnapshot;
    TSet<FGuid> Touched;
    for (FGuid Id : Change.RemovedItemIds)
    {
        if (!Id.IsValid() || Touched.Contains(Id) || !BackendItemIndices.Contains(Id))
            return RequireBackendSnapshot(TEXT("InvalidDeltaRemoval"), FailureReason);
        Touched.Add(Id);
        Candidate.Items.RemoveAll([Id](const auto& Item) { return Item.ItemId == Id; });
    }
    for (const auto& Item : Change.UpdatedItems)
    {
        if (Touched.Contains(Item.ItemId) || !BackendItemIndices.Contains(Item.ItemId))
            return RequireBackendSnapshot(TEXT("InvalidDeltaUpdate"), FailureReason);
        Touched.Add(Item.ItemId);
        *Candidate.Items.FindByPredicate([&Item](const auto& Existing) { return Existing.ItemId == Item.ItemId; }) = Item;
    }
    for (const auto& Item : Change.AddedItems)
    {
        if (!Item.ItemId.IsValid() || Touched.Contains(Item.ItemId) || BackendItemIndices.Contains(Item.ItemId))
            return RequireBackendSnapshot(TEXT("InvalidDeltaAddition"), FailureReason);
        Touched.Add(Item.ItemId); Candidate.Items.Add(Item);
    }
    TSet<FGuid> Containers;
    for (const auto& Container : Change.ContainerChanges)
    {
        if (Containers.Contains(Container.ContainerId)) return RequireBackendSnapshot(TEXT("DuplicateDeltaContainer"), FailureReason);
        Containers.Add(Container.ContainerId);
        auto* Existing = Candidate.Containers.FindByPredicate([&Container](const auto& C) { return C.ContainerId == Container.ContainerId; });
        if (Existing) *Existing = Container; else Candidate.Containers.Add(Container);
    }
    TSet<FString> Slots;
    for (const auto& Slot : Change.SlotChanges)
    {
        if (Slots.Contains(Slot.SlotTag)) return RequireBackendSnapshot(TEXT("DuplicateDeltaSlot"), FailureReason);
        Slots.Add(Slot.SlotTag);
        auto* Existing = Candidate.Slots.FindByPredicate([&Slot](const auto& S) { return S.SlotTag == Slot.SlotTag; });
        if (Existing) *Existing = Slot; else Candidate.Slots.Add(Slot);
    }
    Candidate.Revision = Change.NewRevision;
    FName ValidationReason;
    if (!BackendInventoryState::Validate(Candidate, ValidationReason)) return RequireBackendSnapshot(ValidationReason, FailureReason);
    BackendSnapshot = MoveTemp(Candidate);
    RebuildBackendIndices();
    constexpr int32 MaxRememberedTransactions = 128;
    if (BackendTransactionOrder.Num() >= MaxRememberedTransactions)
    { BackendAppliedTransactions.Remove(BackendTransactionOrder[0]); BackendTransactionOrder.RemoveAt(0); }
    BackendTransactionOrder.Add(Delta.TransactionId); BackendAppliedTransactions.Add(Delta.TransactionId, Hash);
    if (!bNoOp) OnBackendInventoryChanged.Broadcast();
    return EBackendInventoryDeltaApplyResult::Applied;
}

bool UItemManagerComponent::Func_GetBackendContainerForItem(FGuid OwnerItemId, FBackendInventoryContainer& Container) const
{
    Container = FBackendInventoryContainer{};
    if (!OwnerItemId.IsValid()) return false;
    for (const auto& C : BackendSnapshot.Containers) if (C.OwnerItemId == OwnerItemId) { Container = C; return true; }
    return false;
}
bool UItemManagerComponent::Func_GetBackendContainerByStorageTag(const FString& StorageTag, FBackendInventoryContainer& Container) const
{
    Container = FBackendInventoryContainer{};
    bool Found = false;
    for (const auto& C : BackendSnapshot.Containers) if (C.StorageTag == StorageTag)
    { if (Found) { Container = FBackendInventoryContainer{}; return false; } Container = C; Found = true; }
    return Found;
}
