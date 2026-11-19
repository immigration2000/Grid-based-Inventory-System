# 아이템 정의 임포트

적용 파일은 프로젝트 루트의 **`DT_ItemDefinition.Expanded.json`**이다. 현재 BP `ST_ItemDefinition`의 `DisplayName`, `CategoryTag`, `ItemTags`, `ItemSize`, `Icon`, `Weight`, `MaxStack`, `ItemLevel`을 사용한다. `Name`은 DataTable 행 이름이다.

에디터에서 기존 `/Game/Data/DataTables/ItemDef/DT_ItemDefinition`을 열고 **Reimport With New File**로 이 JSON을 선택한 뒤 저장한다. 예상 행 개수는 **532개**다. 기존 282행 파일에 덧붙이는 패치가 아니라 전체 임포트 파일이므로 이 파일 하나만 적용한다.

## 포함 범위

| 분류 | 원본 수량 | 포함 수량 |
|---|---:|---:|
| 수집품 | 270 | 100 |
| 부착물 | 433 | 100 |
| 가방·체스트리그 | 45 | 45 |
| 헬멧·방탄복 | 48 | 48 |
| 소모품 | 30 | 30 |
| 탄약 | 71 | 71 |
| 총기 | 50 | 50 |
| 카드키 | 59 | 59 |
| 실제 아이템 합계 | 1,006 | **503** |
| 이전 컨테이너 테스트 정의 | 29 | 29 |
| 최종 DataTable | | **532** |

월드의 Safe·Small Safe 같은 파밍 오브젝트는 인벤토리 아이템과 별도 자료여서 이 DT에 넣지 않았다. 확장 상자·안전금고·홀더 테스트 ID 29개는 기존 더미 로그인과 샘플이 계속 동작하도록 유지했다.

수집품과 부착물은 **기존 더미가 사용하는 ID를 먼저 유지**하고, 나머지는 원본 하위 분류와 등급을 묶어 순환 선택했다. 동일 묶음 안에서는 숫자 ID 순으로 골라 재생성 결과가 일정하다. 전투 성능이나 시세 순위로 선택한 목록이 아니다. 기존 더미·미리보기·샘플의 모든 `ItemDefinitionID`가 포함되는지 검사했다.

`Fixtures/DT_ItemDefinition.ContainerTest.json`도 동일한 내용이다. 이전에 이 파일을 임포트 경로로 지정했다면 그대로 재임포트해도 된다. 루트의 이전 `DT_ItemDefinition.json`은 282개 원본 목록으로 보존했다.

## 필드 매핑과 남은 기본값

- 원본 `length`는 가로 `ItemSize.X`, `width`는 세로 `ItemSize.Y`다. 소모품은 `sizeW/sizeH`, 가방·리그는 휴대 크기인 `itemSize.length/width`를 사용한다. 내부 보관 칸수와 휴대 크기를 섞지 않는다.
- `ItemLevel`은 원본 `grade` 또는 컨테이너의 `itemLevel`을 사용한다. 원본 값 0은 그대로 유지한다. 테스트 컨테이너도 미확정 등급이므로 0이다.
- 탄약 크기·무게는 `data/raw/ammo_raw.json`을 함께 참조했다. 일부 소모품과 가방·리그의 원본에 무게가 없어 기존 프로젝트 값 또는 테스트 기본값 1.0을 사용했고, 보고서에 기록했다.
- `MaxStack`은 현재 프로젝트의 테스트 정책인 탄약 60, 나머지 1이다. 원본 자료에서 모든 아이템별 실제 중첩 한도를 확인한 값은 아니다.
- 부착물 100개와 카드키 59개는 대응하는 개별 텍스처가 아직 프로젝트에 없어 `T_Sample` 아이콘을 사용한다. **총 159개**이며 원본 아이콘 파일명과 해당 ID를 보고서의 `IconFallbacks`에 기록했다. 나머지는 프로젝트에 있는 텍스처를 연결했다.
- 태그는 현재 등록된 GameplayTag만 사용한다. 무기별 부착물 호환 정보, 내구도, 카드키 맵/사용 횟수 등 현재 `ST_ItemDefinition`에 없는 속성을 임포트 JSON에 임의 필드로 넣지 않았다.

## 출처와 재생성

원본은 [DeltaForceAsset 데이터](https://github.com/immigration2000/DeltaForceAsset/tree/cc4931efa10aef3d0911f3ee2307ec854a46edd7/data)다. 해당 커밋은 `cc4931efa10aef3d0911f3ee2307ec854a46edd7`이며, 공식 위키와 외부 자료를 모은 참조 저장소다. 상세 출처는 저장소 README에 있다. 최신 게임의 완전한 실시간 목록이라는 뜻은 아니다.

`ItemDefinitionImportReport.json`에 입력 파일별 SHA256, 선택된 ID·분류, 아이콘 대체, 기본값을 기록했다.

```powershell
# 위 커밋의 DeltaForceAsset 체크아웃 경로를 지정한다.
# Expanded JSON, ContainerTest 호환 파일, 보고서만 갱신한다.
# 활성 LoginResponse.json과 .uasset은 수정하지 않는다.
python Fixtures/build_item_definitions.py --source-dir 'D:/References/DeltaForceAsset'

# 기존 컨테이너 더미와의 참조·배치 호환성 검사
python Fixtures/build_container_fixtures.py --check
```

`build_container_fixtures.py`도 Expanded 파일을 우선 읽도록 변경했다. 컨테이너 더미를 다시 생성해도 수집품·부착물 수량과 `ItemLevel`이 유지된다.

JSON·등록 태그·로컬 아이콘·중복 ID·아이템 크기·더미 참조 검사는 수행했다. 이번 파일의 UE 임포트와 PIE 실행 검증은 별도다.
