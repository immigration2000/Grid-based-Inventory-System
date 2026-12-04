#include "Data/BackendInventoryJson.h"
#include "Dom/JsonObject.h"
#include "Serialization/JsonReader.h"
#include "Serialization/JsonSerializer.h"
#include "Serialization/JsonWriter.h"

namespace BackendInventoryJson
{
namespace Wire
{
bool Object(const FString& Body, TSharedPtr<FJsonObject>& Out)
{ return FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Body), Out) && Out.IsValid(); }
bool Text(const FJsonObject& J, const TCHAR* Key, FString& Out, bool bEmpty = false)
{ return J.HasTypedField<EJson::String>(Key) && J.TryGetStringField(Key, Out) && (bEmpty || !Out.IsEmpty()); }
bool Boolean(const FJsonObject& J, const TCHAR* Key, bool& Out)
{ return J.HasTypedField<EJson::Boolean>(Key) && J.TryGetBoolField(Key, Out); }
bool Integer(const FJsonObject& J, const TCHAR* Key, int32& Out, int32 Minimum = 0)
{
    double V = 0;
    if (!J.HasTypedField<EJson::Number>(Key) || !J.TryGetNumberField(Key, V) || !FMath::IsFinite(V) || V < Minimum || V > MAX_int32 || V != FMath::FloorToDouble(V)) return false;
    Out = static_cast<int32>(V); return true;
}
bool Revision(const FJsonObject& J, const TCHAR* Key, FString& Out)
{
    if (!Text(J, Key, Out) || Out.Len() > 19 || Out[0] == '0') return false;
    int64 Value = 0;
    for (TCHAR C : Out)
    {
        if (C < '0' || C > '9' || Value > (MAX_int64 - (C - '0')) / 10) return false;
        Value = Value * 10 + (C - '0');
    }
    return Value > 0;
}
bool Guid(const FJsonObject& J, const TCHAR* Key, FGuid& Out, bool bNullable = false)
{
    if (bNullable && J.HasTypedField<EJson::Null>(Key)) { Out.Invalidate(); return true; }
    FString V;
    return Text(J, Key, V) && FGuid::ParseExact(V, EGuidFormats::DigitsWithHyphens, Out) && Out.IsValid();
}
FString GuidText(FGuid Id) { return Id.ToString(EGuidFormats::DigitsWithHyphens).ToLower(); }
template<typename T, typename F>
bool Array(const FJsonObject& J, const TCHAR* Key, TArray<T>& Out, F Read)
{
    const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
    if (!J.TryGetArrayField(Key, Values) || !Values) return false;
    for (const auto& V : *Values)
    {
        const TSharedPtr<FJsonObject>* Child = nullptr;
        if (!V.IsValid() || !V->TryGetObject(Child) || !Child || !Child->IsValid()) return false;
        T Item;
        if (!Read(**Child, Item)) return false;
        Out.Add(MoveTemp(Item));
    }
    return true;
}
bool Location(const FJsonObject& J, FBackendInventoryLocation& Out)
{
    FString Type;
    if (!Text(J, TEXT("type"), Type) || !Guid(J, TEXT("containerId"), Out.ContainerId, true)
        || !Integer(J, TEXT("gridIndex"), Out.GridIndex, -1) || !Boolean(J, TEXT("rotated"), Out.bRotated)) return false;
    if (Type == TEXT("Grid")) Out.Type = EBackendInventoryLocationType::Grid;
    else if (Type == TEXT("EquipmentSlot")) Out.Type = EBackendInventoryLocationType::EquipmentSlot;
    else return false;
    if (J.HasTypedField<EJson::Null>(TEXT("slotTag"))) Out.SlotTag.Reset();
    else if (!Text(J, TEXT("slotTag"), Out.SlotTag)) return false;
    if (J.HasTypedField<EJson::Null>(TEXT("cellPosition"))) Out.bHasCellPosition = false;
    else
    {
        const TSharedPtr<FJsonObject>* Point = nullptr;
        if (!J.TryGetObjectField(TEXT("cellPosition"), Point) || !Point || !Point->IsValid()
            || !Integer(**Point, TEXT("x"), Out.CellPosition.X) || !Integer(**Point, TEXT("y"), Out.CellPosition.Y)) return false;
        Out.bHasCellPosition = true;
    }
    if (Out.Type == EBackendInventoryLocationType::Grid)
        return Out.ContainerId.IsValid() && Out.GridIndex >= 0 && Out.bHasCellPosition && Out.SlotTag.IsEmpty();
    return !Out.ContainerId.IsValid() && Out.GridIndex == -1 && !Out.bRotated && !Out.SlotTag.IsEmpty()
        && (!Out.bHasCellPosition || Out.CellPosition == FIntPoint::ZeroValue);
}
bool Item(const FJsonObject& J, FBackendInventoryItem& Out)
{
    const TSharedPtr<FJsonObject>* L = nullptr;
    return Guid(J, TEXT("itemId"), Out.ItemId) && Text(J, TEXT("definitionId"), Out.DefinitionId)
        && Integer(J, TEXT("quantity"), Out.Quantity, 1)
        && J.HasTypedField<EJson::Number>(TEXT("maxDurability")) && J.TryGetNumberField(TEXT("maxDurability"), Out.MaxDurability) && FMath::IsFinite(Out.MaxDurability) && Out.MaxDurability >= 0
        && J.HasTypedField<EJson::Number>(TEXT("currentDurability")) && J.TryGetNumberField(TEXT("currentDurability"), Out.CurrentDurability) && FMath::IsFinite(Out.CurrentDurability)
        && Out.CurrentDurability >= 0 && Out.CurrentDurability <= Out.MaxDurability
        && J.TryGetObjectField(TEXT("location"), L) && L && L->IsValid() && Location(**L, Out.Location);
}
bool Container(const FJsonObject& J, FBackendInventoryContainer& Out)
{
    return Guid(J, TEXT("containerId"), Out.ContainerId) && Guid(J, TEXT("ownerItemId"), Out.OwnerItemId, true)
        && Text(J, TEXT("layoutId"), Out.LayoutId) && Text(J, TEXT("storageTag"), Out.StorageTag)
        && Integer(J, TEXT("level"), Out.Level) && Boolean(J, TEXT("isAccessible"), Out.bIsAccessible)
        && Array(J, TEXT("grids"), Out.Grids, [](const FJsonObject& G, FBackendInventoryGrid& V)
            { return Integer(G, TEXT("width"), V.Width, 1) && Integer(G, TEXT("height"), V.Height, 1); }) && !Out.Grids.IsEmpty();
}
bool Slot(const FJsonObject& J, FBackendInventorySlot& Out)
{ return Text(J, TEXT("slotTag"), Out.SlotTag) && Guid(J, TEXT("itemId"), Out.ItemId, true); }
bool ScopeRevision(const FJsonObject& J, FBackendScopeRevision& Out)
{ return Text(J, TEXT("scopeId"), Out.ScopeId) && Revision(J, TEXT("revision"), Out.Revision); }
bool ScopeChange(const FJsonObject& J, FBackendInventoryScopeChange& Out)
{
    const TArray<TSharedPtr<FJsonValue>>* Removed = nullptr;
    if (!Text(J, TEXT("scopeId"), Out.ScopeId) || !Revision(J, TEXT("baseRevision"), Out.BaseRevision)
        || !Revision(J, TEXT("newRevision"), Out.NewRevision)
        || !Array(J, TEXT("addedItems"), Out.AddedItems, Item) || !Array(J, TEXT("updatedItems"), Out.UpdatedItems, Item)
        || !Array(J, TEXT("containerChanges"), Out.ContainerChanges, Container) || !Array(J, TEXT("slotChanges"), Out.SlotChanges, Slot)
        || !J.TryGetArrayField(TEXT("removedItemIds"), Removed) || !Removed) return false;
    for (const auto& V : *Removed)
    {
        FString TextId; FGuid Id;
        if (!V.IsValid() || !V->TryGetString(TextId) || !FGuid::ParseExact(TextId, EGuidFormats::DigitsWithHyphens, Id) || !Id.IsValid()) return false;
        Out.RemovedItemIds.Add(Id);
    }
    return true;
}
TSharedRef<FJsonObject> WriteLocation(const FBackendInventoryLocation& L)
{
    auto J = MakeShared<FJsonObject>();
    J->SetStringField(TEXT("type"), L.Type == EBackendInventoryLocationType::Grid ? TEXT("Grid") : TEXT("EquipmentSlot"));
    if (L.ContainerId.IsValid()) J->SetStringField(TEXT("containerId"), GuidText(L.ContainerId)); else J->SetField(TEXT("containerId"), MakeShared<FJsonValueNull>());
    J->SetNumberField(TEXT("gridIndex"), L.GridIndex);
    if (L.bHasCellPosition)
    { auto P = MakeShared<FJsonObject>(); P->SetNumberField(TEXT("x"), L.CellPosition.X); P->SetNumberField(TEXT("y"), L.CellPosition.Y); J->SetObjectField(TEXT("cellPosition"), P); }
    else J->SetField(TEXT("cellPosition"), MakeShared<FJsonValueNull>());
    J->SetBoolField(TEXT("rotated"), L.bRotated);
    if (!L.SlotTag.IsEmpty()) J->SetStringField(TEXT("slotTag"), L.SlotTag); else J->SetField(TEXT("slotTag"), MakeShared<FJsonValueNull>());
    return J;
}
}

bool ReadSnapshot(const FString& Body, FBackendInventorySnapshot& Out, FString& Error)
{
    TSharedPtr<FJsonObject> J; FBackendInventorySnapshot S;
    if (!Wire::Object(Body, J) || !Wire::Integer(*J, TEXT("schemaVersion"), S.SchemaVersion) || S.SchemaVersion != 1
        || !Wire::Text(*J, TEXT("definitionVersion"), S.DefinitionVersion) || !Wire::Text(*J, TEXT("rulesVersion"), S.RulesVersion)
        || !Wire::Text(*J, TEXT("inventoryScope"), S.InventoryScope) || !Wire::Revision(*J, TEXT("revision"), S.Revision)
        || !Wire::Array(*J, TEXT("items"), S.Items, Wire::Item) || !Wire::Array(*J, TEXT("containers"), S.Containers, Wire::Container)
        || !Wire::Array(*J, TEXT("slots"), S.Slots, Wire::Slot)) { Error = TEXT("InvalidInventoryResponse"); return false; }
    Out = MoveTemp(S); Error.Reset(); return true;
}

bool ReadResult(const FString& Body, FBackendInventoryOperationResult& Out, FString& Error)
{
    TSharedPtr<FJsonObject> J; FBackendInventoryOperationResult R;
    auto Fail = [&Error]() { Error = TEXT("InvalidOperationResponse"); return false; };
    if (!Wire::Object(Body, J) || !Wire::Guid(*J, TEXT("requestId"), R.RequestId) || !Wire::Text(*J, TEXT("status"), R.Status)
        || !Wire::Boolean(*J, TEXT("retryable"), R.bRetryable)
        || !Wire::Array(*J, TEXT("baseRevisions"), R.BaseRevisions, Wire::ScopeRevision)
        || !Wire::Array(*J, TEXT("newRevisions"), R.NewRevisions, Wire::ScopeRevision)) return Fail();
    if (!J->HasTypedField<EJson::Null>(TEXT("errorCode")))
    { if (!Wire::Text(*J, TEXT("errorCode"), R.ErrorCode)) return Fail(); R.bHasErrorCode = true; }
    if (!J->HasTypedField<EJson::Null>(TEXT("delta")))
    {
        const TSharedPtr<FJsonObject>* D = nullptr;
        if (!J->TryGetObjectField(TEXT("delta"), D) || !D || !D->IsValid() || !Wire::Guid(**D, TEXT("transactionId"), R.Delta.TransactionId)
            || !Wire::Array(**D, TEXT("scopeChanges"), R.Delta.ScopeChanges, Wire::ScopeChange)) return Fail();
        R.bHasDelta = true;
    }
    if (R.Status == TEXT("Applied"))
    {
        if (!R.bHasDelta || R.bHasErrorCode || R.Delta.ScopeChanges.Num() != 1 || R.BaseRevisions.Num() != 1 || R.NewRevisions.Num() != 1) return Fail();
        const auto& C = R.Delta.ScopeChanges[0];
        if (C.ScopeId != R.BaseRevisions[0].ScopeId || C.ScopeId != R.NewRevisions[0].ScopeId
            || C.BaseRevision != R.BaseRevisions[0].Revision || C.NewRevision != R.NewRevisions[0].Revision) return Fail();
    }
    else if (R.Status != TEXT("Rejected") || R.bHasDelta || !R.bHasErrorCode) return Fail();
    Out = MoveTemp(R); Error.Reset(); return true;
}

bool ReadLogin(const FString& Body, FBackendLoginInfo& Out, FString& Token, FString& Error)
{
    TSharedPtr<FJsonObject> J; FBackendLoginInfo Info; FString Secret, Expiry;
    if (!Wire::Object(Body, J) || !Wire::Guid(*J, TEXT("playerId"), Info.PlayerId) || !Wire::Text(*J, TEXT("userId"), Info.UserId)
        || !Wire::Text(*J, TEXT("token"), Secret) || !Wire::Text(*J, TEXT("expiresAt"), Expiry) || !FDateTime::ParseIso8601(*Expiry, Info.ExpiresAt))
    { Error = TEXT("InvalidLoginResponse"); return false; }
    Out = MoveTemp(Info); Token = MoveTemp(Secret); Error.Reset(); return true;
}

bool WriteCommand(const FBackendInventoryCommand& C, FString& Body, FString& Error)
{
    auto Fail = [&Error]() { Error = TEXT("InvalidInventoryCommand"); return false; };
    auto IsLocationType = [](EBackendInventoryLocationType Type) { return Type == EBackendInventoryLocationType::Grid || Type == EBackendInventoryLocationType::EquipmentSlot; };
    if (!IsLocationType(C.Source.Type) || !IsLocationType(C.Destination.Type)) return Fail();
    if (!C.RequestId.IsValid() || !C.ItemId.IsValid() || C.DefinitionVersion.IsEmpty() || C.ExpectedRevisions.Num() != 1
        || (C.bHasQuantity && C.Quantity <= 0)) return Fail();
    const TCHAR* Name = nullptr;
    switch (C.Operation)
    {
    case EBackendInventoryOperation::Move: Name = TEXT("Move"); break;
    case EBackendInventoryOperation::Rotate: Name = TEXT("Rotate"); break;
    case EBackendInventoryOperation::Equip: Name = TEXT("Equip"); break;
    case EBackendInventoryOperation::Unequip: Name = TEXT("Unequip"); break;
    case EBackendInventoryOperation::Swap: Name = TEXT("Swap"); break;
    case EBackendInventoryOperation::Merge: Name = TEXT("Merge"); break;
    case EBackendInventoryOperation::Split: Name = TEXT("Split"); break;
    default: return Fail();
    }
    auto Source = Wire::WriteLocation(C.Source), Destination = Wire::WriteLocation(C.Destination);
    FBackendInventoryLocation Valid;
    if (!Wire::Location(*Source, Valid) || !Wire::Location(*Destination, Valid)) return Fail();
    if ((C.Operation == EBackendInventoryOperation::Swap || C.Operation == EBackendInventoryOperation::Merge) && !C.TargetItemId.IsValid()) return Fail();
    if (C.Operation == EBackendInventoryOperation::Split && !C.bHasQuantity) return Fail();
    if (C.bHasQuantity && C.Operation != EBackendInventoryOperation::Split && C.Operation != EBackendInventoryOperation::Merge) return Fail();
    auto J = MakeShared<FJsonObject>();
    J->SetStringField(TEXT("requestId"), Wire::GuidText(C.RequestId)); J->SetStringField(TEXT("operation"), Name);
    J->SetStringField(TEXT("itemId"), Wire::GuidText(C.ItemId)); J->SetObjectField(TEXT("source"), Source); J->SetObjectField(TEXT("destination"), Destination);
    J->SetStringField(TEXT("definitionVersion"), C.DefinitionVersion);
    TArray<TSharedPtr<FJsonValue>> Revisions;
    for (const auto& R : C.ExpectedRevisions)
    {
        auto V = MakeShared<FJsonObject>(); V->SetStringField(TEXT("scopeId"), R.ScopeId); V->SetStringField(TEXT("revision"), R.Revision);
        FString Check; if (R.ScopeId.IsEmpty() || !Wire::Revision(*V, TEXT("revision"), Check)) return Fail();
        Revisions.Add(MakeShared<FJsonValueObject>(V));
    }
    J->SetArrayField(TEXT("expectedRevisions"), Revisions);
    if (C.TargetItemId.IsValid()) J->SetStringField(TEXT("targetItemId"), Wire::GuidText(C.TargetItemId));
    if (C.bHasQuantity) J->SetNumberField(TEXT("quantity"), C.Quantity);
    FString Serialized;
    if (!FJsonSerializer::Serialize(J, TJsonWriterFactory<>::Create(&Serialized))) return Fail();
    Body = MoveTemp(Serialized); Error.Reset(); return true;
}
}
