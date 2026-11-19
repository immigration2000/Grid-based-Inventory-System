# 컨테이너 레이아웃과 더미 로그인

첨부 인계 문서 `DeltaForce_CardHolder_SafeBox_ExpansionCrate_Handoff_2026-11-11.md`의 용량 표를 반영했다. 첨부 영상의 대표 용량 표시와 프로젝트의 기존 구조체·태그·아이콘도 대조했다. 자료가 제시한 범위이며 최신 게임 전체 종류를 뜻하지 않는다.

## 먼저 적용할 두 JSON

이번에는 **두 DataTable을 먼저 재임포트**해야 한다. JSON 변경만으로 에디터의 `.uasset`이 바뀌지는 않는다.

| 에디터의 기존 DataTable | 임포트할 JSON | 내용 |
|---|---|---|
| `/Game/Data/DataTables/ContainerLayout/DT_ContainerLayout` | 루트 `DT_ContainerLayout.json` | 총 46개: 기존 17개 + 확장 상자 20개 + 안전금고 4개 + 카드홀더 5개 |
| `/Game/Data/DataTables/ItemDef/DT_ItemDefinition` | 루트 `DT_ItemDefinition.Expanded.json` | 수집품 100개 + 부착물 100개 + 나머지 303개 + 컨테이너 테스트 정의 29개, 총 532개 |

기존 DT 에셋에서 **Reimport With New File**로 해당 파일을 선택하고 저장한다. 기존 DT와 Row Struct를 그대로 사용한다. 임포트 후 행 개수가 각각 46개, 532개인지 확인한다. C++ 빌드는 필요 없다.

아이템 JSON은 추가 행만 든 패치가 아니라 **선택한 전체 아이템을 포함하는 임포트 파일**이다. `Fixtures/DT_ItemDefinition.ContainerTest.json`에도 같은 532개 행을 동기화했다. 원본 루트 `DT_ItemDefinition.json`은 이전 282개 목록으로 남겨 두었으므로, 확장 목록 적용에는 `DT_ItemDefinition.Expanded.json`을 선택한다. 현재 BP `ST_ItemDefinition`에 추가된 `ItemLevel`을 두 파일 모두 유지한다. 분류별 수량·선택 기준·아이콘 및 기본값은 `ITEM_DEFINITIONS.md`에 정리했다.

29개 새 컨테이너의 실제 게임 아이템 ID·휴대 크기는 자료에 없으므로 `Test_Container_*` 테스트 ID를 사용했다. 이 정의들의 휴대 크기 `1×1`, 무게 0, 일부 공용 아이콘은 테스트용 값이며 내부 보관 크기와 다르다. 실제 데이터로 전환할 때 교체한다.

## 기본 로그인 테스트

로그인 화면은 `LoadMockLoginResult()`로 `Fixtures/LoginResponse.json`을 읽는다. 두 DT를 적용한 뒤 PIE를 새로 시작하고 Login 버튼을 누른다. ID/PW는 더미 경로에서 사용하지 않는다.

현재 버튼은 텍스트와 아이콘을 표시하는 연결이 없으므로 **위에서부터 순서로 구분**한다.

| 버튼 | 이름 | 가로×세로 | 내용 |
|---|---|---|---|
| 1 | Main Stash | 9×45 | 기존 5개 + 맨 아래 오른쪽 `(8,44)` 배터리 |
| 2 | Premium Ammo Crate | 9×8 | 두 종류 탄약 스택 |
| 3 | Premium Gear Crate | 9×8 | 헬멧·방탄복 |
| 4 | Premium Med Crate | 9×8 | 회전한 구급상자·주사기 |
| 5 | Premium Weapon Crate | 9×8 | 소총·회전한 권총 |
| 6 | G.T.I. Material Crate | 9×16 | 수집품 3개 |

여러 크기의 아이템을 그리드 가장자리에도 배치해 경계 잘림과 재사용 위치 오류를 확인하도록 했다.

기본 응답의 `StashContainers`에는 다음 세 컨테이너도 들어간다. 이 배열 이름은 현재 C++ 저장 형식에 따른 것으로, 모두 창고 버튼에 표시한다는 의미는 아니다.

| 영역 | LayoutRowName | InstalledSlotIndex | 장착 상태 |
|---|---|---:|---|
| Pocket | `Pocket` | -1 | 장착 아이템 없이 독립 1×1 슬롯 5개 |
| 안전금고 | `SafeBox_Premium` | -1 | `InstalledBoxItem.Location.EquipmentSlotTag = Slot.SafeBox` |
| 카드홀더 | `CardHolder_Advanced_PerMap` | -1 | `InstalledBoxItem.Location.EquipmentSlotTag = Slot.KeyHolder` |

기본 응답은 **컨테이너 9개, 창고 버튼 6개**다. `Func_GetVisibleStashContainerGUIDs()`의 기존 `InstalledSlotIndex >= 0` 규칙을 유지한다. GUID는 `ContainerLayoutCatalog.json → DefaultContainerGUIDs`에 기록돼 있고 `Func_GetStashContainer`로 조회할 수 있다.

현재 `WBP_Loadout.Init`에는 Pocket·SafeBox·KeyHolder를 데이터로 초기화하는 연결이 없다. JSON을 로드해도 로드아웃 화면에 자동 표시되지는 않는다. 실제 연결 시 GUID로 조회한 데이터를 각 `WBP_Container.StashData`에 전달하고 `Init`을 호출해야 한다. 아래 미리보기 프로필로 레이아웃 자체는 지금 확인할 수 있다.

## 확장 상자 20종 테스트

`Profiles`의 응답을 `LoginResponse.json`에 복사하고 PIE를 다시 시작한다. 각 파일은 전체 로그인 응답이며 모두 Pocket·Premium Safe Box·Advanced Card Holder를 포함한다.

| 프로필 파일 | 추가 창고 | 창고 버튼 수 |
|---|---|---:|
| `LoginResponse.Default.json` | 위 기본 구성 | 6 |
| `LoginResponse.Crates.FileWeapon.json` | File 1종 + Weapon 3종 | 5 |
| `LoginResponse.Crates.Material.json` | Material 5종 | 6 |
| `LoginResponse.Crates.MedGear.json` | Med 2종 + Gear 3종 | 6 |
| `LoginResponse.Crates.AmmoItemCollectible.json` | Ammo·Item·Collectible 각 2종 | 7 |
| `LoginResponse.AllExpansions.json` | 확장 상자 20종 전부 | 21 |

```powershell
Copy-Item -LiteralPath 'Fixtures/Profiles/LoginResponse.Crates.Material.json' -Destination 'Fixtures/LoginResponse.json'

# 기본 구성 복원
Copy-Item -LiteralPath 'Fixtures/Profiles/LoginResponse.Default.json' -Destination 'Fixtures/LoginResponse.json'
```

현재 `StashBtnList`는 스크롤 없는 VerticalBox다. 21개를 모두 표시하는 프로필은 화면 높이를 넘을 수 있으므로 우선 분할 프로필로 테스트한다. 20개 설치 상태는 테스트용이며 실제 창고 레벨별 설치 슬롯 제한을 뜻하지 않는다.

File Box는 `Folder`에 속하는 기존 아이템을 확인할 수 없어 비워 뒀다. 빈 창고 전환 테스트에도 사용한다. Collectible Crate의 Golden Gazelle은 레이아웃용 샘플이며, 현재 아이템 구조체에 Gold/Red 희귀도 필드가 없어 실제 등급 제한 검증을 뜻하지 않는다.

## Pocket·안전금고·카드홀더 미리보기

`Profiles/Preview`의 10개 프로필은 **기존 창고 위젯 한 개를 빌려 레이아웃을 보여 주는 전용 테스트 응답**이다. 실제 플레이어 데이터의 메인 창고 구성으로 사용하지 않는다. 이 프로필에서만 미리보기 컨테이너를 설치 슬롯 0으로 지정한다.

```powershell
# 독립 Pocket 슬롯 5개
Copy-Item -LiteralPath 'Fixtures/Profiles/Preview/LoginResponse.Pocket.json' -Destination 'Fixtures/LoginResponse.json'

# Premium 안전금고: 3×2
Copy-Item -LiteralPath 'Fixtures/Profiles/Preview/LoginResponse.SafeBox_Premium.json' -Destination 'Fixtures/LoginResponse.json'

# Advanced 카드홀더: 한 맵 기준 독립 1×1 슬롯 6개
Copy-Item -LiteralPath 'Fixtures/Profiles/Preview/LoginResponse.CardHolder_Advanced_PerMap.json' -Destination 'Fixtures/LoginResponse.json'
```

명령 하나를 선택해 실행하고 PIE를 다시 시작한다. 안전금고 4종과 카드홀더 5종의 프로필이 모두 있다.

카드홀더 용량은 **맵마다** 4/6/9/12/15슬롯이다. 독립 `1×1` Grid들의 집합으로 표현해 여러 칸 크기의 아이템이 슬롯을 가로질러 들어가지 않게 했다. 5열로 줄바꿈하는 배열은 개발 편의용 임시 표현이며 실제 게임 UI 배열을 확정한 것이 아니다. 카드키 종류 제한은 기존 `Storage.KeyHolder` 정책과 별도로 검사해야 한다.

현재 `FStashData`에 `MapId` 필드가 없어 `PerMap` 이름만으로 맵 분리가 구현되지는 않는다. 더미는 한 테스트 맵의 슬롯만 표현하며 카탈로그의 `TestMap_A`는 외부 설명용이다. 실제 구현 시 `MapId → 컨테이너/카드 목록` 연결이 필요하다. 여러 맵의 홀더를 동일 `Slot.KeyHolder`에 중복 장착하지 않았다.

## 파일 역할과 검증 범위

| 파일 | 용도 |
|---|---|
| 루트 `DT_ContainerLayout.json` | DT 임포트 전용 `Name`/`Grids` 필드 |
| 루트 `DT_ItemDefinition.Expanded.json` | 수집품·부착물을 각 100개로 제한한 전체 아이템 DT 임포트 파일 |
| `DT_ItemDefinition.ContainerTest.json` | Expanded와 같은 532개 행을 가진 호환 파일 |
| `ItemDefinitionImportReport.json` | 원본 커밋·선택 ID·아이콘 대체·확인되지 않은 기본값 목록 |
| `ContainerLayoutCatalog.json` | 이름·용량·출처·정책 참고·아이콘·기본 GUID 매핑. DT 임포트 대상 아님 |
| `ContainerLayoutSamples.json` | 전체 46개 레이아웃 각각의 독립 `FStashData` 샘플. 로그인 응답 형식이 아님 |
| `Profiles/**/*.json` | 현재 로그인 로더용 전체 응답 |
| `LoginResponse.SingleStash.json` | 이전 작업 전의 단일 창고 백업 |
| `build_container_fixtures.py` | 데이터 재생성 및 참조 검증 |
| `build_item_definitions.py` | 참조 저장소 데이터에서 아이템 정의 재생성 |

카탈로그의 아이콘 경로는 참고 메타데이터다. `WBP_StashBtn`에 이미지 표시 로직을 이번 작업에서 추가하지 않았다.

보관 규칙·희귀도·사망 시 보존·기간 만료는 레이아웃과 별개다. 이번에는 `DT_StorageRules.json`이나 C++ 동작을 변경하지 않았다. 특히 기존 규칙의 File/Item 행 누락, SafeBox의 `bAllowAnyItem=true`, 희귀도 검사 부재는 이 JSON으로 해결되지 않는다. 초기화 성공이 모든 Add/Move 정책의 완성을 뜻하지 않는다.

```powershell
# 재생성: 활성 LoginResponse.json도 기본 구성으로 돌아간다.
python Fixtures/build_container_fixtures.py

# 파일을 쓰지 않고 생성 결과·참조·GUID·아이콘·범위·겹침·장착 슬롯 검사
# 활성 프로필을 바꾼 상태에서는 LoginResponse.json 차이를 보고한다.
python Fixtures/build_container_fixtures.py --check
```

이 검사는 UE의 JSON 임포트/실행 검증을 대체하지 않는다. DT 재임포트 후 PIE에서 ① 9×45→9×8→9×16 전환, ② 크기가 다른 아이템 재사용, ③ File Box로 전환 시 아이템 제거, ④ Pocket 슬롯 분리, ⑤ 안전금고 회전·경계 배치를 확인한다.

`LobbyResponse.json`은 현재 더미 로그인 경로에서 읽지 않으므로 변경하지 않았다.
