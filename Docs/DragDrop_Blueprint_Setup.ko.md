# 드래그·드롭 이동 / 장착 연결

이 문서는 2026-11-20 저장본을 기준으로 한다. C++ 데이터 처리는 구현했고 아래 BP 연결은 에디터에서 직접 진행한다. `.uasset`은 이 작업에서 수정하지 않았다.

## 0. C++ 적용과 처리 범위

에디터에서 작업을 저장하고 종료한 다음 `GridInventorySystemEditor / Development Editor / Win64`를 빌드하고 다시 연다. 새 UPROPERTY·delegate와 `FPlayerData.EquippedItems`가 추가됐으므로 이번에는 에디터 재시작을 포함한다. 임시 검증 프로젝트의 DLL은 원본 프로젝트에 복사하지 않는다.

핵심 진입점은 BPC_ItemManager가 상속받는 **`Func_DropItem(DraggedItem, TargetLocation)`**이다. 다음 네 경로를 처리한다.

- Grid → Grid: 같은 컨테이너 안의 이동과 다른 컨테이너로 이동.
- Grid → EquipmentSlot: 헬멧·방탄복·무기·가방·리그·안전금고·카드홀더 장착.
- EquipmentSlot → Grid: 사용자가 지정한 칸으로 해제. 공간/종류 제한에 실패하면 장착 유지.
- EquipmentSlot → EquipmentSlot: 호환되는 빈 슬롯으로 이동.

이번 단계에서는 이미 찬 슬롯/칸에 드롭하면 실패 처리한다. 장비 자동 교체·스택 병합·아이템 스왑은 자동 실행하지 않는다. 기존 별도 Swap/Merge 함수는 유지한다.

`OnInventoryChanged`는 관리 데이터 변경이 성공한 뒤 발생한다. 실패 시 원본 데이터를 유지하고 이벤트를 발생시키지 않는다. 장착된 일반 장비는 BPC의 `EquippedItems`, 컨테이너 장비는 기존 `StashContainers[ItemGUID].InstalledBoxItem`에 저장한다. 장비 표시 위젯만 바꾸는 방식으로 처리하지 않는다.

## 1. DD_DragDrop 변수 변경

위치: `/Game/Blueprints/Framework/DD_DragDrop`.

| 변수 | 타입 | 설정 |
|---|---|---|
| `ItemData` | C++ `InventoryItem` | 기존 유지, Expose on Spawn |
| `Widget` | **UserWidget Object Reference** | 기존 WBP_Item 전용 타입에서 변경, Expose on Spawn |
| `GrabOffsetInCells` | Vector2D | 추가, Expose on Spawn |

`Widget`을 넓힌 이유는 WBP_EquipmentSlot에서도 같은 DragDropOperation을 생성하기 때문이다. ItemData는 드래그 시작 시점의 복사본으로 유지한다. 드래그 시작 때 BPC에서 아이템을 제거하거나 `Clear_Item`을 호출하지 않는다.

## 2. WBP_Item: 드래그 생성

위치: `WBP_Item → OnDragDetected`.

현재 Create Widget → Init 성공 확인 → Create Drag Drop Operation 흐름은 유지한다. 앞에 다음 값을 계산한다.

```text
ScreenPointer = PointerEvent.GetScreenSpacePosition
LocalPointer  = AbsoluteToLocal(MyGeometry, ScreenPointer)
LocalSize     = GetLocalSize(MyGeometry)
NormalizedGrab = LocalPointer / LocalSize       // X/Y 각각 나누기
EffectiveSize = SwapIntPoint(ItemDef.ItemSize, ItemData.Location.bRotated)
GrabOffsetInCells = NormalizedGrab * MakeVector2D(EffectiveSize.X, EffectiveSize.Y)
```

LocalSize의 X/Y가 0 이하이거나 ItemGUID가 유효하지 않으면 Operation=None을 반환한다.

`Create Drag Drop Operation` 핀은 다음처럼 연결한다.

```text
Class              = DD_DragDrop
DefaultDragVisual  = 방금 생성하고 Init에 성공한 WBP_Item
ItemData           = Self.ItemData
Widget             = Self
GrabOffsetInCells  = 위 계산값
Pivot              = Top Left
Offset             = NormalizedGrab * -1
```

이렇게 해야 아이콘을 집은 위치와 목표 칸 계산이 일치한다. 드래그 비주얼의 bIsDragging=true, ItemData 입력과 Init 성공 확인은 기존대로 유지한다.

Operation 생성 성공 후 원본 Self의 `Set Render Opacity(0.3)`은 선택 사항이다. 사용한다면 **WBP_Item.Init 시작에서 Set Render Opacity(1.0)**도 추가한다. 풀에서 재사용된 위젯에 투명도가 남지 않게 하기 위해서다.

DD_DragDrop의 `Drop`과 `Drag Cancelled` 두 이벤트에서 공통 함수를 호출한다.

```text
IsValid(Widget)
  → Widget.SetRenderOpacity(1.0)
```

원본을 `Collapsed`로 숨기거나 부모에서 떼지 않는다. 취소·실패 시 재생성할 필요 없이 원래 화면이 남는다.

## 3. WBP_Grid: 목적지 식별 정보

위치: `WBP_Grid`에 변수와 `Set_Context` 함수를 추가한다.

| 변수 | 타입 |
|---|---|
| `Comp` | BPC_ItemManager Object Reference |
| `ContainerGUID` | Guid |
| `GridIndex` | Integer |

`Set_Context(InComp, InContainerGUID, InGridIndex)`는 이 세 변수를 저장한다.

위치: **WBP_Container.Init와 Update_Container**. Comp는 Init에서 기존 BPI_Getter 경로로 가져와 캐시한다.

- 새 WBP_Grid 생성 시 `Set_Context(Comp, StashData.ContainerGUID, 현재 루프 Index)`를 **Grid.Init보다 먼저** 호출한다.
- 재사용 Grid의 `Update_Grid`를 호출하기 전에도 같은 Set_Context를 호출한다.
- GridIndex는 `ContainerData.Grids`의 배열 인덱스다. GridPosition이나 셀 인덱스와 다르다.

그리드가 활성화됐을 때 **WBP_Grid 자신의 Visibility는 Visible**로 설정한다. 현재 `Update_Grid`의 `SetVisibility(SelfHitTestInvisible)`를 Visible로 바꾼다. Init에서도 Visible로 맞춘다. 빈 영역에서도 드롭 대상이 돼야 한다. `Clear_Grid`의 Collapsed는 유지한다. 아이콘 위젯/장식 이미지는 HitTestInvisible을 사용해도 된다.

## 4. WBP_Grid.OnDrop

Override `OnDrop`을 추가한다. 현재 OnDragOver의 빈 로직을 이동 처리에 재사용하지 않는다.

```text
Operation → Cast To DD_DragDrop
  실패 → Return false
  성공 → IsValid(Comp) 확인
       → ScreenPointer = PointerEvent.GetScreenSpacePosition
       → LocalPointer = AbsoluteToLocal(CV_Items.GetCachedGeometry, ScreenPointer)
       → DT_ItemDefinition에서 DD.ItemData.ItemDefinitionID 조회
       → Func_GetDropCellPosition
       → 성공하면 Make ItemLocation
       → Comp.Func_DropItem(DD.ItemData, TargetLocation)
```

`Func_GetDropCellPosition` 핀:

| 핀 | 값 |
|---|---|
| GridLocalPointer | 위 LocalPointer |
| GrabOffsetInCells | DD.GrabOffsetInCells |
| CellSize | UISetting.CellSize |
| ItemSize | DT에서 읽은 **회전 전** ItemSize |
| GridSize | Self.GridData.GridSize |
| bRotated | DD.ItemData.Location.bRotated |
| TargetCell | 출력, 목표 좌상단 셀 |

이 함수는 집은 위치를 빼고 가장 가까운 셀로 스냅한다. 회전 크기와 경계를 확인하며 바깥 좌표를 Clamp해서 안쪽으로 밀어 넣지 않는다. 겹침과 저장 정책은 Func_DropItem이 최종 검사한다.

`Make ItemLocation` 핀:

```text
LocationType    = Grid
ContainerGUID   = Self.ContainerGUID
GridIndex       = Self.GridIndex
CellPosition    = TargetCell
bRotated        = DD.ItemData.Location.bRotated
EquipmentSlotTag = None
```

좌표 계산 기준은 **CV_Items의 Geometry**다. Grid 루트나 Viewport 위치를 직접 나누면 패딩·스크롤·DPI에 따라 어긋난다. 현재 UGP_Cells에 Overlay 슬롯 패딩 2가 있으므로 CV_Items와 셀 영역의 시작점도 일치시키고, 셀 영역에만 있는 외곽 패딩은 제거하거나 두 영역에 동일하게 적용한다.

우리 DD로 인식한 드롭은 처리 결과가 실패여도 **OnDrop.ReturnValue=true**로 소비한다. 부모가 같은 드롭을 다시 처리하지 않게 하기 위해서다. 성공 여부는 `FAddItemResult.bIsSuccess`로 분기하고 실패면 `FailureReason`을 표시한다. 좌표 계산 실패도 인식된 DD라면 소비한다.

여기서 `SetPosition`으로 원본 위젯을 직접 이동하거나, GetStashContainer로 가져온 구조체 복사본에 Add/Remove하지 않는다. BPC 성공 이벤트가 화면 갱신을 담당한다.

## 5. WBP_EquipmentSlot: 타입과 드롭

위치: `/Game/Blueprints/UI/WBP_EquipmentSlot`.

기존 `OnItemDrop` dispatcher의 Item과 `SetSlot` 입력이 **BP ST_InventoryItem**이다. 사용을 계속한다면 C++ `InventoryItem`으로 교체한다. 이번 공통 드롭 경로에서는 기존 `OnItemDrop → WBP_Loadout.Func_OnItemDrop → SetSlot` 체인을 분리한다. 기존 체인은 Item 입력도 비어 있고 SetSlot도 구현이 없다.

변수:

```text
Comp             : BPC_ItemManager reference
ItemData         : C++ InventoryItem
bHasItem         : Boolean
EquipmentSlotTag : 기존 GameplayTag 유지
```

`OnDrop`:

```text
Operation → Cast To DD_DragDrop
  실패 → Return false
  성공 → Make ItemLocation
           LocationType = EquipmentSlot
           EquipmentSlotTag = Self.EquipmentSlotTag
           ContainerGUID = invalid Guid
           GridIndex = -1
         → Comp.Func_DropItem(DD.ItemData, TargetLocation)
         → 실패면 FailureReason 표시
         → Return true
```

드롭 전 SetSlot으로 아이콘을 바꾸지 않는다. 빈 슬롯인지와 장비 종류 검사는 C++에서 한다.

| 슬롯 태그 | 허용 종류 |
|---|---|
| Slot.Helmet | Helmet |
| Slot.Armor | Armor |
| Slot.Backpack | Backpack |
| Slot.ChestRig | ChestRig |
| Slot.Sidearm | Pistol |
| Slot.Primary01 / Primary02 | Pistol·Melee를 제외한 Weapon 하위 분류 |
| Slot.Melee | Melee |
| Slot.SafeBox / KeyHolder | 해당 종류로 구분된 SecureCase |

가방/리그 레이아웃은 기존 `..._<ItemDefinitionID>` 행 이름을 조회한다. 다른 이름이면 BPC 기본값의 `ContainerLayoutOverrides`에 `ItemDefinitionID → LayoutRowName`을 등록한다. 실제 SafeBox/Holder 정의를 추가할 때는 동일 Category만으로 두 종류를 구분할 수 없으므로 `EquipmentSlotOverrides`에도 종류를 등록한다. 기존 Test_Container_SafeBox_* / Test_Container_CardHolder_*는 테스트 이름에 맞춰 구분된다.

아이템 정의에는 가방·리그 45종이 있지만 현재 DT 레이아웃에는 그중 일부만 있다. 없는 종류는 `ContainerLayoutNotFound`로 실패하고 원본을 유지한다. 아래 테스트 프로필의 Sling/DRC는 현재 레이아웃이 있다.

## 6. 장착 표시와 장착 아이템 드래그

`WBP_EquipmentSlot.Refresh_Slot`을 만든다.

```text
Comp.Func_GetEquippedItem(EquipmentSlotTag)
  true  → ItemData 저장, bHasItem=true
        → DT_ItemDefinition의 Icon으로 Image_icon 설정
  false → ItemData 기본값, bHasItem=false
        → UISetting의 해당 슬롯 기본 아이콘 표시
```

빈 슬롯도 정상 상태이므로 Refresh 성공으로 처리한다. 기본 아이콘을 못 찾았다고 슬롯 전체를 Collapsed로 숨기지 않는다. 빈 슬롯은 드롭을 받아야 한다.

EquipmentSlot의 `OnMouseButtonDown`은 bHasItem일 때만 DetectDragIfPressed(LeftMouseButton)를 반환한다. `OnDragDetected`에서는 Func_GetEquippedItem으로 최신 ItemData를 다시 읽고 WBP_Item 드래그 비주얼을 만든다. 2번과 같은 방식으로 DD를 생성한다.

장비 슬롯은 표시 크기가 고정되어 있으므로 다음처럼 **슬롯 Geometry 내 커서 비율**로 GrabOffset을 계산한다.

```text
NormalizedGrab = AbsoluteToLocal(MyGeometry, ScreenPointer) / GetLocalSize(MyGeometry)
GrabOffsetInCells = NormalizedGrab * EffectiveItemSize
Pivot = TopLeft
Offset = -NormalizedGrab
Widget = Self
```

WBP_Item 드래그 비주얼의 ItemData.Location은 **EquipmentSlot 상태 그대로** 전달한다. 임의의 SourceContainerGUID를 넣지 않는다. 그래야 C++이 장착 해제 경로로 처리한다.

## 7. WBP_Loadout.Init / Refresh_Loadout

Construct에서 실행하던 배열 준비·바인딩을 명시적 Init/BindFunc로 옮긴다. 디자인 프리뷰가 필요하면 PreConstruct의 IsDesignTime 분기에는 아이콘 표시만 둔다.

1. Comp를 받거나 기존 getter로 가져와 유효성을 확인한다.
2. EquipmentSlots에 기존 7개 + KeyHolderSlot + SafeBoxSlot을 넣는다.
3. 각 슬롯에 Comp와 위 표에 맞는 EquipmentSlotTag를 설정한다.
4. 주머니용 이름 없는 WBP_Container를 `PocketContainer`로 바꾸고 Is Variable을 켠다.
5. 슬롯-컨테이너 매핑에 ChestRig/Backpack 외에 KeyHolderZeroDam/SafeBoxContainer도 등록한다.
6. Refresh_Loadout을 호출하고 성공 시 Init=true를 반환한다. 기존 Init은 현재 false만 반환한다.

`Refresh_Loadout`:

- 각 슬롯의 Refresh_Slot 호출.
- Pocket은 `Func_GetContainerByStorageTag(Storage.Pocket)`로 조회해 PocketContainer에 표시.
- Backpack/ChestRig/SafeBox/KeyHolder는 `Func_GetEquippedItem(SlotTag)`의 ItemGUID를 `Func_GetStashContainer`에 넣어 내부 컨테이너를 조회.
- 장착 아이템이 없으면 해당 내부 컨테이너 위젯을 `Clear_Container`.

컨테이너 표시 공통 함수 `Present_Container(TargetWidget, Data)`를 만들면 반복을 줄일 수 있다.

```text
TargetWidget.GridWidgets.Length == 0
  true  → StashData = Data
        → TargetWidget.SetVisibility(SelfHitTestInvisible)
        → TargetWidget.Init (성공 확인)
  false → TargetWidget.Update_Container(Data) (성공 확인)
        → TargetWidget.Load_Items (성공 확인)
```

첫 장착 전에 Clear_Container로 숨긴 위젯은 Init만 호출해도 자동으로 다시 표시되지 않는다. 위의 SetVisibility가 필요하다. 이동 때마다 Init을 반복하지 않는다.

## 8. UI 갱신 이벤트는 WBP_TabStash에서 한 번 바인딩

현재 WBP_TabStash.Init의 WBP_Loadout.Init 호출이 연결되지 않은 상태다. 순서를 다음처럼 연결한다.

```text
Comp 확보
  → WBP_Stash.Init 성공 확인
  → WBP_Loadout.Init 성공 확인
  → BindFunc
  → Return true
```

Tab의 BindFunc에서 `Comp.OnInventoryChanged`에 `OnHandleInventoryChanged`를 한 번만 바인딩한다. bIsBound를 두거나 해당 이벤트를 먼저 Unbind한 뒤 Bind한다. Destruct에서는 같은 이벤트만 Unbind한다. 다른 위젯의 바인딩까지 지우는 UnbindAll은 사용하지 않는다.

```text
OnHandleInventoryChanged
  → WBP_Stash.Refresh_Stash
  → WBP_Loadout.Refresh_Loadout
```

`WBP_Stash.Refresh_Stash`는 현재 `StashContainer.StashData.ContainerGUID`로 최신 데이터를 다시 조회한다. 현재 작업의 일반 이동에서는 레이아웃이 그대로이므로 `StashData = 최신 데이터 → Load_Items`면 된다. LayoutRowName이 바뀌면 Update_Container 성공 후 Load_Items를 호출한다. 창고 전환 버튼의 기존 Update_Container → Load_Items 흐름은 유지한다.

Grid/Item/EquipmentSlot마다 같은 BPC 이벤트를 중복 바인딩하지 않는다. Tab이 두 패널을 순서대로 갱신한다.

## 9. 테스트 데이터와 순서

전용 프로필 `Fixtures/Profiles/LoginResponse.DragDrop.json`을 추가했다. 기존 기본 응답에 Sling Bag `(0,5)`와 DRC 리그 `(2,5)`를 메인 창고에 넣었다. 활성 LoginResponse는 자동으로 바꾸지 않았다.

```powershell
Copy-Item -LiteralPath 'Fixtures/Profiles/LoginResponse.DragDrop.json' -Destination 'Fixtures/LoginResponse.json'
```

필요한 DT는 이전에 만든 46개 레이아웃 / 532개 아이템 정의를 임포트한 상태여야 한다.

1. 메인 창고의 아이템을 같은 그리드의 빈 칸으로 드롭.
2. 이미 찬 칸 / 경계 밖 / 보관 종류가 맞지 않는 확장 상자로 드롭해 원본 유지 확인.
3. Gear Crate의 헬멧은 HelmetSlot, 방탄복은 ArmorSlot에 장착. 반대 슬롯은 실패해야 한다.
4. Weapon Crate의 소총은 Primary01/02, 권총은 Sidearm에 장착.
5. 장착 아이템을 선택한 그리드 셀에 되돌리기. 공간 부족이면 장착 유지.
6. 메인 창고의 Sling/DRC를 각 슬롯에 장착하고 내부 그리드 표시 확인.
7. 가방 안에 아이템을 넣고 가방 해제 → 재장착해 내용물 유지 확인. 자기 자신/자기 하위 컨테이너 안으로 가방을 넣는 드롭은 실패해야 한다.
8. UI 밖에 놓거나 Esc로 취소했을 때 원본 아이템·투명도 유지 확인.

현재 드롭은 원래 회전 상태를 사용한다. 드래그 중 R키 회전 입력은 별도 BP 입력 작업이며 이번 연결에 자동 추가되지 않는다.

## 10. 저장에 사용할 스냅샷

`Func_WriteInventoryToPlayerData(LocalPlayerData)`를 호출하면 현재 컨테이너와 일반 EquippedItems를 갱신한다. UserID/레벨 등 다른 정보는 유지하고, 중복 구형 StashItems/InstalledStashBoxes는 비운다. 실제 파일/서버 저장은 기존 저장 경로에서 이 스냅샷을 사용한다.

JSON 로더도 선택적인 `EquippedItems` 배열을 읽도록 변경했다. 일반 장비를 이 배열에 저장하고, 가방/리그/안전금고/홀더를 이 배열과 InstalledBoxItem 양쪽에 중복 저장하지 않는다.

## 검증 기록

원본 에디터를 유지한 상태에서 임시 프로젝트로 UE 5.8.4 Development Editor 빌드에 성공했다. `GridInventory.Inventory` 자동화 테스트 5개(DropGeometry, EquipmentDrop, GridDrop, SnapshotAndLoad, StorageEquipment)가 모두 통과했다. 테스트는 임시 네이티브 DT를 사용하며 실제 WBP 연결·DPI·스크롤·마우스 상호작용의 PIE 검증을 대체하지 않는다.
