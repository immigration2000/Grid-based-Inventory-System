# 로컬 .NET API ↔ UE ↔ MSSQL

기준: [kimhoyul/WepApiStudy의 ServerStudy](https://github.com/kimhoyul/WepApiStudy/tree/master/ServerStudy).
같은 Controller → ApplicationDbContext → EF Core → MSSQL 구성을 사용한다.
프로젝트는 .NET 10이다. 별도 Repository 계층, Redis, JWT, 아이템별 SQL 테이블은 추가하지 않았다.

## 이번 단계의 범위

- 로그인 후 MSSQL의 플레이어 인벤토리를 UE에 로드한다.
- UE에서 이동/장착/해제한 현재 BPC 상태를 저장 버튼으로 업로드한다.
- 다시 로그인하면 저장한 상태를 복원한다.
- 최초 실행에만 DragDrop fixture로 데모 계정을 만든다. 서버 재실행/재로그인 때 기존 DB를 덮어쓰지 않는다.
- `Players` 테이블 하나: `UserID`, `PasswordHash`, `PlayerJson`, `InventoryVersion`, `UpdatedAt`.
- `PlayerJson`은 `nvarchar(max)`에 보관한다. 창고/장비를 이 단계에서 SQL 테이블 여러 개로 분리하지 않는다.
- 세션은 서버 메모리에 8시간 보관하고 재시작 때 없어진다. 비밀번호는 ASP.NET PasswordHasher로 해시한다.
- 버전이 다른 저장 요청은 HTTP 409로 거절한다. 로그인/세션 없이 저장할 수 없다.

이것은 **로컬 학습용 스냅샷 저장 서버**다. 위치/크기/카테고리/아이템 생성 권한 등 게임 규칙은 아직 UE에서 판정한다.
서버는 GUID 중복, 기본 위치 형식, 수량, 계정, 저장 버전을 검사한다. 아이템 위조, 그리드 겹침이나 카테고리 위반을 모두 검증하는 서버 권한 구조는 아니다.
따라서 외부 서비스에 배포하는 단계는 아니다. 기본 주소는 `127.0.0.1`이고 Development 환경에서만 시작한다.

## 코드 위치

| 파일 | 역할 |
|---|---|
| `Inventory.Api/Program.cs` | Controller/EF 등록, 최초 DB와 데모 계정 생성 |
| `Inventory.Api/Data/ApplicationDbContext.cs` | MSSQL의 Players 접근 |
| `Inventory.Api/Models/PlayerAccount.cs` | DB 모델 및 로그인/저장 요청 모델 |
| `Inventory.Api/Controllers/LoginController.cs` | 비밀번호 확인 → 세션 발급 → 플레이어 데이터 반환 |
| `Inventory.Api/Controllers/InventoryController.cs` | 인벤토리 조회와 저장 |
| `Inventory.Api/Data/PlayerJson.cs` | UE JSON 형식 처리와 기본 유효성 검사 |
| `Inventory.Api/Data/SessionStore.cs` | 로그인 계정과 Bearer 토큰 연결 |
| `Start-LocalApi.ps1` | 로컬 API 실행 |
| `Smoke-Test.ps1` | 실제 MSSQL 로그인/조회/저장/재로그인 확인 |

## 1. 실행 준비

### SDK

이번 작업에서는 다음 사용자 전용 경로에 .NET 10 SDK를 설치했다.

```powershell
& "$env:LOCALAPPDATA\GridInventory\dotnet\dotnet.exe" --version
```

`Start-LocalApi.ps1`은 이 SDK가 있으면 우선 사용한다. 다른 PC에서는 .NET 10 SDK를 설치해도 된다.

### MSSQL

기본 연결 문자열은 다음과 같다. DB 비밀번호를 UE에 넣지 않는다.

```text
Server=(localdb)\MSSQLLocalDB;Database=GridInventoryDev;Integrated Security=true;Encrypt=true;TrustServerCertificate=true;Connect Timeout=15
```

현재 PC에서는 SQL Server LocalDB 엔진이 확인되지 않았고, 설치 시도가 관리자 권한 부족으로 종료됐다.
설치 파일은 Microsoft 서명이 유효한 것을 확인했다.

```text
C:\Users\user\AppData\Local\Temp\grid-api-setup\SqlLocalDB.msi
```

관리자 계정으로 설치한 후 PowerShell에서 다음을 실행한다.

```powershell
& 'C:\Program Files\Microsoft SQL Server\160\Tools\Binn\SqlLocalDB.exe' info
& 'C:\Program Files\Microsoft SQL Server\160\Tools\Binn\SqlLocalDB.exe' start MSSQLLocalDB
```

SQL Server Express 전체 엔진을 설치했다면 실행할 때 연결 문자열만 바꾼다.

```powershell
.\Server\Start-LocalApi.ps1 -ConnectionString 'Server=.\SQLEXPRESS;Database=GridInventoryDev;Integrated Security=true;Encrypt=true;TrustServerCertificate=true'
```

`TrustServerCertificate=true`는 현재 로컬 개발 연결에 한정한 설정이다.

## 2. API 먼저 실행

프로젝트 루트에서:

```powershell
.\Server\Start-LocalApi.ps1
```

현재 기본 주소는 `http://127.0.0.1:9999`다.
처음 실행하면 EF의 `EnsureCreatedAsync`가 DB/테이블을 생성하고 최초 계정만 삽입한다.
이미 계정이 있으면 저장 데이터와 비밀번호를 유지한다.

데모 로그인:

```text
ID: demo-player-001
PW: DevInventory!123
```

학습용 기본 계정이다. 비밀번호를 바꾸려면 **최초 DB 생성 전에** 환경 변수 `Seed__Password`를 설정한다.
기존 계정의 비밀번호는 재시작이나 설정 변경만으로 바뀌지 않는다.

`EnsureCreated`는 첫 스키마 생성용이다. 이후 모델을 변경하면 기존 테이블이 자동 수정되지는 않는다.
DB 구조 변경이 시작되는 시점에 기준 저장소처럼 EF Migration을 도입해야 한다.

다른 PowerShell에서 실제 SQL 왕복을 확인한다.

```powershell
.\Server\Smoke-Test.ps1
```

이 스크립트는 동일한 인벤토리 내용으로 저장을 한 번 실행하므로 저장 버전만 1 증가한다.
PIE에 로그인하기 전에 실행한다. 이미 로그인한 UE가 있으면 스크립트 실행 후 다시 로그인해야 한다.

## 3. UE C++ 다시 빌드

이번에 `Subsystem_Network`의 반영 속성/함수가 추가됐다. 원본 에디터의 DLL은 교체하지 않았다.
열려 있는 UE 작업을 저장하고 에디터를 종료한 뒤 프로젝트의 Editor 타깃을 빌드하고 다시 연다.

UE의 API 주소는 `Config/DefaultGame.ini`에 있다.

```ini
[/Script/GridInventorySystem.Subsystem_Network]
BaseUrl=http://127.0.0.1:9999/api
```

## 4. WBP_Login의 호출 교체

위치: `/Game/Blueprints/UI/WBP_Login` → Event Graph → `Login.OnClicked`.

현재 흐름:

```text
Login.OnClicked → EnableLoading(true) → LoadMockLoginResult
```

변경:

```text
Login.OnClicked
  → EnableLoading(true)
  → Get Game Instance Subsystem(Subsystem_Network)
  → TryLogin
```

`TryLogin.res`에는 이미 있는 `BuildNetLoginRequest`의 출력 `res`를 연결한다.

| 핀 | 연결 |
|---|---|
| BuildNetLoginRequest.ID | ID EditableText → GetText |
| BuildNetLoginRequest.PW | PW EditableText → GetText |
| TryLogin.Target | Get Subsystem_Network |
| TryLogin.res | BuildNetLoginRequest.res |

`TryLogin`은 기존에 실행선이 끊긴 채 놓여 있으므로 그 노드를 재사용해도 된다.
`LoadMockLoginResult` 호출은 이 실행 흐름에서 분리한다. 두 함수를 모두 실행하지 않는다.
PW EditableText의 Designer 속성 `Is Password`도 활성화한다.

`BP_ThirdPersonHUD.OnHandleTryLoginCompleted`의 성공 경로는 그대로 사용한다.

```text
로그인 성공 → Comp.LoadData → Lobby.Init → 화면 표시
```

실패 후 다시 입력할 수 있게 다음 처리를 확인한다.

- `bSuccess=False`: 기존 오류 모달 뒤 `CurrentWidget`을 `WBP_Login`으로 Cast → `EnableLoading(false)`.
- `Comp.LoadData=False`: 같은 방식으로 로그인 화면의 로딩을 해제한다.
- `Lobby.Init=False`: 이미 있는 `LastWidget` Cast 경로의 `EnableLoading`에 `bIsEnable=false`를 명시한다.
- API 실패 원인은 `Subsystem_Network.LastError`에서 확인할 수 있다.

## 5. WBP_TabStash에 수동 저장 버튼 추가

자동 저장은 아직 연결하지 않는다. 먼저 성공/실패를 눈으로 확인할 수 있는 저장 버튼으로 검증한다.

### 버튼

위치: `/Game/Blueprints/UI/WBP_TabStash` → Designer.
버튼 `BT_SaveInventory`를 추가하고 `Is Variable`을 켠다. 텍스트는 `저장`.

### 완료 이벤트 바인딩

`WBP_TabStash.BindFunc`의 기존 `OnInventoryChanged` 바인딩 다음, 성공 Return 전에 추가한다.

1. `Get Game Instance Subsystem(Subsystem_Network)`.
2. `Unbind Event from OnSaveInventoryCompleted`.
3. `Bind Event to OnSaveInventoryCompleted`.
4. 두 노드 모두 **동일한 Self + OnHandleSaveInventoryCompleted** 델리게이트를 사용한다.

함수/이벤트 `OnHandleSaveInventoryCompleted`의 입력:

| 입력 | 타입 |
|---|---|
| bSuccess | Boolean |
| Error | String |

완료 처리:

```text
OnHandleSaveInventoryCompleted
  → BT_SaveInventory.SetIsEnabled(true)
  → Branch(bSuccess)
      True  → Print String("저장 완료")
      False → Print String(Error)
```

`Destruct`에도 동일 델리게이트의 `Unbind Event from OnSaveInventoryCompleted`를 추가한다.
기존 인벤토리 변경 이벤트의 Unbind는 유지한다.

### 클릭

```text
BT_SaveInventory.OnClicked
  → Get Subsystem_Network
  → Branch(bIsRequestInFlight)
      True  → 종료
      False → BT_SaveInventory.SetIsEnabled(false)
            → Subsystem_Network.SaveInventory(ItemManager = 이 TabStash의 Comp)
```

바인딩이 먼저 완료되어 있어야 한다. 저장 요청이 즉시 실패해도 완료 이벤트에서 버튼을 다시 활성화한다.
`SaveInventory` 내부에서 `Comp.Func_WriteInventoryToPlayerData`를 호출하므로 BP에서 별도 스냅샷을 만들 필요 없다.
완료 뒤 `Comp.LoadData`, `Init`, `Refresh_Stash`를 호출하지 않는다. 현재 화면과 BPC의 상태를 그대로 유지한다.

## 6. 실제 복원 확인

1. API 실행 → `/health/ready` 또는 Smoke-Test로 MSSQL 연결 확인.
2. PIE에서 서버 계정으로 로그인.
3. 창고 아이템 위치 변경, 헬멧 장착, 리그 장착/해제 등 실행.
4. `저장` 클릭 → `저장 완료` 확인.
5. PIE 종료 후 다시 실행하여 로그인.
6. 위치/장비/가방 내부 아이템이 저장한 상태로 돌아오는지 확인.

저장 버튼은 **누른 순간의 상태**를 저장한다. 요청 중 추가로 이동한 내용은 다음 저장 때 반영된다.
PIE 종료 직전 비동기 저장은 완료 전에 프로세스가 종료될 수 있으므로 현재 단계에서는 종료 전에 명시적으로 저장한다.

| 오류 | 의미 / 대응 |
|---|---|
| ConnectionFailed | API 미실행, 포트/주소 불일치 또는 응답 시간 초과 |
| InvalidCredentials | ID/PW 불일치 |
| NotLoggedInToServer | 더미 로그인 상태이거나 서버 로그인 전 저장 |
| HTTP_401 | 세션 만료/서버 재시작. 재로그인 필요 |
| InventoryVersionConflict | 다른 저장이 먼저 반영됨. 저장을 반복해 덮어쓰지 말고 재로그인하여 최신 상태 확인 |
| ServerUnavailable | API에서 DB 등 내부 오류. API 콘솔 확인 |
| HTTP_400 | 요청 형식/기본 유효성 검사 실패. 다른 Error 문자열이 있다면 해당 원인 확인 |

시간 초과는 DB 저장 성공 후 응답만 유실된 경우도 있다. 자동 재시도로 버전을 올리지 않는다.
재로그인하면 서버의 현재 버전/스냅샷을 확인할 수 있다. 재로그인은 저장하지 않은 로컬 변경을 대체한다.

## API 형식

```text
POST /api/login       Body: { "UserID": "...", "UserPW": "..." }
GET  /api/inventory   Header: Authorization: Bearer <AccessToken>
PUT  /api/inventory   Header: Authorization: Bearer <AccessToken>
                      Body: { "InventoryVersion": 1, "PlayerData": { ... } }
GET  /health/live     API 프로세스 확인
GET  /health/ready    실제 MSSQL 테이블 조회 확인
```

로그인 응답은 기존 FPlayerData JSON에 `AccessToken`, `InventoryVersion` 두 필드를 더한 형태다.
UE는 `OnTryLoginCompleted`로 기존과 동일한 `FPlayerData`를 전달한다.
저장 성공 응답은 `{ "InventoryVersion": 2 }`다.
로그인 토큰은 UE Subsystem의 private 필드에만 유지하고 로그/인벤토리 JSON에 저장하지 않는다.

## 검증 기록과 한계

- .NET API 빌드: 성공, 경고 0/오류 0.
- UE 5.8 Editor 빌드: 임시 프로젝트에서 UHT/C++/링크 성공.
- UE 자동화: 기존 인벤토리 5개 + 네트워크 JSON 계약 1개, 총 6개 성공.
- HTTP 테스트: 로그인 실패, 세션 누락, 이동/장비 저장과 재로그인 복원, 버전 충돌, 계정 불일치, 중복 GUID/수량/소스 컨테이너 검사 성공.
- 실제 UE FJsonObjectConverter가 출력한 compact GUID/camel case/enum JSON을 HTTP로 전송하여 저장 성공.
- 위 HTTP 테스트의 DB는 **EF InMemory 대역**이다. MSSQL 저장 성공을 의미하지 않는다.
- 현재 PC의 LocalDB 설치가 관리자 권한으로 중단되어 **실제 MSSQL 왕복은 미검증**이다.
- BP 자산은 직접 수정하지 않았다. 위 로그인/저장 버튼 연결이 필요하다.

HTTP 테스트 재실행:

```powershell
& "$env:LOCALAPPDATA\GridInventory\dotnet\dotnet.exe" run --project .\Server\Inventory.Api.Checks\Inventory.Api.Checks.csproj
```

실제 MSSQL 검증은 반드시 `Start-LocalApi.ps1`와 `Smoke-Test.ps1`로 별도 실행한다.
