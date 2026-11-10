# DA_StashData 창고 테스트 데이터

- 기준 에셋: `/Game/Data/DataAssets/DA_StashData`
- 기준 레이아웃: `DT_ContainerLayout`의 `Stash_Main_00` / `Grid_00` / 9 × 35
- 내용: `DT_ItemDefinition_19Rows.json` 기준 **19종 아이템 19개 인스턴스**
- 검증: 9×35 그리드 경계·중복 점유 검사 통과(81칸 점유), JSON 파싱 통과
- 용도: **테스트 시드 데이터**. 실제 게임 사용자별 저장 데이터로 그대로 공유하지 마세요.

## 사용

1. Unreal Engine 5.8 프로젝트에서 **Python Editor Script Plugin**을 활성화하고 에디터를 재시작합니다.
2. Content Browser에서 `/Game/Data/DataAssets/DA_StashData`를 확인합니다.
3. `ItemData` 배열에 `ST_InventoryItem` 요소가 하나 이상 있는지 확인하세요. 스크립트는 기존 첫 요소를 구조체 템플릿으로 복사합니다.
4. Unreal Editor 메뉴 **Tools → Execute Python Script**에서 `Apply_Stash_Seed_UE58.py`를 선택합니다.
5. Output Log에 `SUCCESS: 19 test items written ...`가 표시되는지 확인합니다.
6. 변경 전 파일은 프로젝트의 `Saved/StashSeedBackups/`에 자동 백업됩니다.

스크립트는 구조체의 필수 필드(ItemGUID, ItemDefinitionID, Quantity, ContainerGUID, GridID, CellPosition)를 찾지 못하거나 타입이 일치하지 않으면 **저장하지 않고 오류로 종료**합니다. Blueprint 사용자 정의 구조체의 실제 필드명이 다른 경우 Python 파일의 `REQUIRED_FIELD_ALIASES`를 맞춰야 합니다.

## 주의

이 환경에는 Unreal Editor 5.8과 `PDA_StashData` / `ST_InventoryItem` 원본 정의가 없어 `.uasset` 내부값을 직접 안전하게 저장하거나, 적용 스크립트를 실엔진에서 검증하지 못했습니다. 따라서 **첨부된 기존 `.uasset`은 변경하지 않았으며** 시드 JSON과 Unreal Editor 적용 스크립트를 제공합니다. `ST_InventoryItem`의 원본 필드·타입에 따라 스크립트 수정이 필요할 수 있습니다.

아이템 아이콘과 정의값은 `DT_ItemDefinition`에 등록되어 있어야 합니다. 시드 JSON의 `DisplayName` 및 `ItemSize`는 배치 검증에 사용한 참고 정보이며, 구조체 `ItemData`에는 ItemDefinitionID로 연결하는 방식입니다.
