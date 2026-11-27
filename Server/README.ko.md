# 로컬 .NET API ↔ UE ↔ MSSQL / SQLite

## 2026-11-27 복원: 로그아웃과 설치 없는 배포

- 로비의 `Btn_Logout` → HUD `RequestLogout` → `Subsystem_Network.LogoutAndSave(ItemMgr)` 순서로 실행한다.
- 성공하면 서버 저장을 먼저 완료하고 해당 토큰을 폐기한다. HUD는 로비 제거 → `Func_ClearInventory` → 새 로그인 위젯 생성 순서로 처리한다. 비밀번호도 비운다.
- 실패하면 로비를 다시 활성화하고 현재 인벤토리를 유지한다. 다른 로그인 세션은 유지하며, 버전 충돌은 기존처럼 409로 거절한다.
- `OnLogoutCompleted(bool, Error)`는 HUD의 `BindFunc`에서 바인딩하고 EndPlay에서 해제한다. `OnSaveInventoryCompleted`와 구분한다.
- 창 닫기/프로세스 강제 종료는 로그아웃 저장과 다르다. 종료 전에 저장 또는 로그아웃을 사용한다.

개발 서버는 루트 `Start-Server.bat`으로 실행한다. 기본 MSSQL 설정은 유지했다. `Database:Provider=SQLite`와 `ConnectionStrings:Inventory=Data Source=Data/Inventory.db`로 파일 DB를 선택할 수 있다. 상대 DB 경로는 서버의 ContentRoot 기준이다.

다른 PC용은 `DeltaForce` 폴더 전체를 복사하여 `Start-Server.bat` → `Start-Client.bat` 순서로 실행한다. SQL Server와 .NET SDK 없이 실행하며 서버 데이터는 `Server/Data/Inventory.db`에 보관한다. 서버 PC가 다르면 `ClientConnection.json`의 BaseUrl을 `http://서버LAN주소:9999/api`로 바꾼다. 상세 설명은 `Portable/README.ko.md`에 있다. 기존 MSSQL 저장 내용은 자동 이전하지 않는다.

Windows Development 클라이언트를 패키징한 뒤 배포 폴더를 다시 만드는 명령:

```powershell
.\Server\Publish-DeltaForce.ps1 -ClientPackagePath '.\Saved\RestoreStage\Windows'
```

UE 5.8 에디터를 종료하고 프로젝트 루트에서 클라이언트까지 다시 생성하려면 다음 검증된 명령을 사용한다. Zen 서버 없이 로컬 파일로 Cook하며, 두 맵을 포함한다.

```powershell
$buildCache = Join-Path $env:TEMP 'GridInventoryReviewDDC'
[Environment]::SetEnvironmentVariable('UE-LocalDataCachePath', $buildCache, 'Process')
& "$env:ProgramFiles/Epic Games/UE_5.8/Engine/Build/BatchFiles/RunUAT.bat" BuildCookRun `
  "-project=$PWD/GridInventorySystem.uproject" -noP4 -platform=Win64 -clientconfig=Development `
  -build -cook -stage -pak -iostore -prereqs -nodebuginfo -unattended -utf8output `
  '-UbtArgs=-NoUBA -MaxParallelActions=3' `
  '-map=/Game/Level/Lvl_ThirdPerson+/Game/Level/Lv_TestMap' `
  "-stagingdirectory=$PWD/Saved/RestoreStage" `
  '-AdditionalCookerOptions=-SkipZenStore -NoZenAutoLaunch -ddc=InstalledNoZenLocalFallback'
```

2026-11-27 이 명령으로 Development 패키징이 성공했고, 배포 클라이언트의 NullRHI 실행에서 실제 GameMode와 서버 주소 INI 적용을 확인했다. 복사된 클라이언트 43개 파일은 원본과 SHA-256이 같았다. 실제 화면 배치와 다른 물리 PC에서의 실행은 별도 확인 대상이다.

재생성 전에 해당 폴더의 서버/클라이언트를 종료한다. 기존 `Server/Data`와 `ClientConnection.json`은 보존한다.

SQLite HTTP 검증:

```powershell
.\Server\Smoke-Test.ps1 -ExpectedDatabase SQLite
.\Server\Test-AccountIsolation.ps1 -ExpectedDatabase SQLite
$env:GRID_CHECK_SQLITE = '1'
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe' run --project .\Server\Inventory.Api.Checks\Inventory.Api.Checks.csproj
Remove-Item Env:GRID_CHECK_SQLITE
```

2026-11-27 검증: 원본 프로젝트의 C++ 빌드, BP 44개 컴파일(오류/경고 0), UE 자동화 6개가 통과했다. SQLite HTTP 회귀 검사는 실제 UE reflection 출력 JSON도 사용했다. 원본 프로젝트의 NullRHI PIE에서 연결 실패 후 복구, 아이템 이동, 로그아웃, BPC/세션 초기화, 재로그인 좌표 복원, 계정 전환을 확인했다. 테스트 좌표는 원래대로 복구했다. 설치된 .NET을 사용하지 않는 실행 조건에서 자체 포함 서버의 시작, 4계정 데이터/버전의 프로세스 재시작 후 유지도 확인했다. 아래는 기존 MSSQL 개발 흐름과 검증 기록이다.

기준: [kimhoyul/WepApiStudy의 ServerStudy](https://github.com/kimhoyul/WepApiStudy/tree/master/ServerStudy).
같은 Controller → ApplicationDbContext → EF Core → MSSQL 구성을 사용한다.
프로젝트는 .NET 10이다. 별도 Repository 계층, Redis, JWT, 아이템별 SQL 테이블은 추가하지 않았다.

## 이번 단계의 범위

- 로그인 후 MSSQL의 플레이어 인벤토리를 UE에 로드한다.
- UE에서 이동/장착/해제한 현재 BPC 상태를 저장 버튼으로 업로드한다.
- 다시 로그인하면 저장한 상태를 복원한다.
- 없는 데모/테스트 계정만 초기 JSON으로 만든다. 서버 재실행/재로그인 때 기존 DB를 덮어쓰지 않는다.
- `Players` 테이블 하나: `UserID`, `PasswordHash`, `PlayerJson`, `InventoryVersion`, `UpdatedAt`.
- `PlayerJson`은 `nvarchar(max)`에 보관한다. 창고/장비를 이 단계에서 SQL 테이블 여러 개로 분리하지 않는다.
- 세션은 서버 메모리에 8시간 보관하고 재시작 때 없어진다. 비밀번호는 ASP.NET PasswordHasher로 해시한다.
- 버전이 다른 저장 요청은 HTTP 409로 거절한다. 로그인/세션 없이 저장할 수 없다.

이것은 **로컬 학습용 스냅샷 저장 서버**다. 위치/크기/카테고리/아이템 생성 권한 등 게임 규칙은 아직 UE에서 판정한다.
서버는 GUID 중복, 기본 위치 형식, 수량, 계정, 저장 버전과 장착 컨테이너의 기본 상태를 검사한다. 아이템 위조, 그리드 겹침이나 카테고리 위반을 모두 검증하는 서버 권한 구조는 아니다.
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
| `Inventory.Api/Data/DevelopmentPlayerSeeder.cs` | 기존 계정을 보존하면서 초기 계정 추가 |
| `Inventory.Api/Seed/Players/*.json` | 테스트 계정별 초기 플레이어 데이터 |
| `Start-LocalApi.ps1` | 로컬 API 실행 |
| `Smoke-Test.ps1` | 실제 MSSQL 로그인/조회/저장/재로그인 확인 |
| `Test-AccountIsolation.ps1` | 세 계정의 아이템 차이·GUID 분리·저장 격리 확인 |

## 1. 실행 준비

### SDK

프로젝트는 .NET 10 SDK와 ASP.NET Core 10 런타임을 사용한다. `Start-LocalApi.ps1`은 사용자 전용 SDK, PATH의 `dotnet`, 프로젝트 UE 버전의 내장 SDK를 차례대로 검사한다. .NET 9만 설치된 경로는 건너뛴다.

```powershell
.\Server\Start-LocalApi.ps1 -DotnetPath 'C:/Program Files/dotnet/dotnet.exe'
```

직접 지정한 경로에도 .NET 10 SDK와 ASP.NET Core 10이 있어야 한다. 자동 선택은 `.\Server\Start-LocalApi.ps1`로 실행한다.

### MSSQL

기본 연결 문자열은 다음과 같다. DB 비밀번호를 UE에 넣지 않는다.

```text
Server=.\SQLEXPRESS;Database=GridInventoryDev;Integrated Security=true;Encrypt=true;TrustServerCertificate=true;Connect Timeout=15
```

2026-11-20 현재 PC의 SQL Express에서 DB 생성과 실제 저장/재로그인 복원을 확인했다. 현재 실행 중인 인스턴스는 다음 명령으로 확인한다.

```powershell
Get-Service 'MSSQL$SQLEXPRESS'
```

LocalDB를 사용하는 다른 PC에서는 연결 문자열을 직접 지정한다.

```powershell
.\Server\Start-LocalApi.ps1 -ConnectionString 'Server=(localdb)\MSSQLLocalDB;Database=GridInventoryDev;Integrated Security=true;Encrypt=true;TrustServerCertificate=true'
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
처음 실행하면 EF의 `EnsureCreatedAsync`가 DB/테이블을 생성하고 없는 초기 계정만 삽입한다.
이미 계정이 있으면 저장 데이터와 비밀번호를 유지한다.

데모 로그인:

```text
ID: demo-player-001
PW: DevInventory!123
```

학습용 기본 계정이다. 비밀번호를 바꾸려면 **최초 DB 생성 전에** 환경 변수 `Seed__Password`를 설정한다.
기존 계정의 비밀번호는 재시작이나 설정 변경만으로 바뀌지 않는다.

추가 테스트 계정 3개는 모두 비밀번호 `DevInventory!123`을 사용한다.

| ID | 플레이어 레벨 | 구성 | 메인 창고 아이템 수 | 전체 그리드 아이템 수 |
|---|---:|---|---:|---:|
| `test-player-001` | 5 | 재료 확장 상자 5종 | 2 | 30 |
| `test-player-002` | 15 | 의료 확장 상자 2종 + 장비 확장 상자 3종 | 3 | 26 |
| `test-player-003` | 30 | 탄약·장비·의료·무기·재료 종합형 | 8 | 32 |

모두 컨테이너 9개(메인, 확장 5개, 포켓, 세이프박스, 키홀더)를 가진다. 위 아이템 수는 그리드에 놓인 아이템 인스턴스 수이며 설치된 상자 원본은 포함하지 않는다. 플레이 중 저장하면 수와 배치는 바뀔 수 있다.

계정마다 아이템/컨테이너 GUID가 다르다. 같은 종류의 아이템은 같은 `ItemDefinitionID`를 사용하되 소유 인스턴스 GUID는 공유하지 않는다. 로그인은 해당 `UserID`의 SQL 행을 읽고, 저장은 Bearer 세션에 연결된 계정만 수정한다.

추가 계정 목록은 `Inventory.Api/appsettings.json`의 `Seed.Accounts`, 초기 아이템은 `Inventory.Api/Seed/Players/<UserID>.json`에서 설정한다. **이미 생성된 계정의 JSON은 이 파일을 수정하거나 재시작해도 초기화되지 않는다.** 기존 데이터 변경은 저장 API로 반영한다.

실제 계정 분리 검증:

```powershell
.\Server\Test-AccountIsolation.ps1
```

이 검사는 계정별 로그인/아이템 차이와 GUID 분리, B 토큰으로 A 데이터를 저장할 때의 거절, A 저장 후 B/C 데이터 유지, 재로그인 복원을 확인한다. A 아이템 위치를 잠시 변경했다가 복원하므로 A의 저장 버전은 2 증가한다. 실행 전 PIE를 종료하고, 실행 후 다시 로그인한다.

`EnsureCreated`는 첫 스키마 생성용이다. 이후 모델을 변경하면 기존 테이블이 자동 수정되지는 않는다.
DB 구조 변경이 시작되는 시점에 기준 저장소처럼 EF Migration을 도입해야 한다.

다른 PowerShell에서 실제 SQL 왕복을 확인한다.

```powershell
.\Server\Smoke-Test.ps1
```

이 스크립트는 동일한 인벤토리 내용으로 저장을 한 번 실행하므로 저장 버전만 1 증가한다.
PIE에 로그인하기 전에 실행한다. 이미 로그인한 UE가 있으면 스크립트 실행 후 다시 로그인해야 한다.

## 3. UE 실행 설정

2026-11-20 연결 작업에서는 프로젝트 C++를 변경하지 않았다. 기존 `Subsystem_Network`와 `ItemManagerComponent`를 사용하도록 BP 세 개를 수정했다. 새 PC에서 시작할 때는 프로젝트의 Editor 타깃을 빌드한다.

UE의 API 주소는 `Config/DefaultGame.ini`에 있다.

```ini
[/Script/GridInventorySystem.Subsystem_Network]
BaseUrl="http://127.0.0.1:9999/api"
```

주소의 따옴표를 유지한다. 따옴표 없이 저장한 값이 `http:`까지만 읽히는 문제를 실제 PIE에서 확인했다.

## 4. WBP_Login에 반영한 흐름

위치: `/Game/Blueprints/UI/WBP_Login` → Event Graph → `Login.OnClicked`.

현재 저장된 흐름:

```text
Login.OnClicked
  → EnableLoading(true)
  → Get Game Instance Subsystem(Subsystem_Network)
  → TryLogin
```

`TryLogin.res`에는 `BuildNetLoginRequest`의 출력 `res`가 연결되어 있다.

| 핀 | 연결 |
|---|---|
| BuildNetLoginRequest.ID | ID EditableText → GetText |
| BuildNetLoginRequest.PW | PW EditableText → GetText |
| TryLogin.Target | Get Subsystem_Network |
| TryLogin.res | BuildNetLoginRequest.res |

기존 `TryLogin` 노드를 재사용했다. `LoadMockLoginResult`는 실행선에서 분리되어 있다.
PW EditableText의 `Is Password`를 활성화했고, `EnableLoading(true)`는 Visible, false는 Collapsed가 되도록 수정했다.

`BP_ThirdPersonHUD.OnHandleTryLoginCompleted`의 성공 경로는 그대로 사용한다.

```text
로그인 성공 → Comp.LoadData → Lobby.Init → 화면 표시
```

실패 후 다시 입력할 수 있도록 다음 경로가 연결되어 있다.

- `bSuccess=False`: 기존 오류 모달 뒤 `ResetLoginLoading` → `CurrentWidget`을 `WBP_Login`으로 Cast → `EnableLoading(false)`.
- `Comp.LoadData=False`: 같은 함수로 로그인 화면의 로딩을 해제한다.
- `Lobby.Init=False`: 이미 있는 `LastWidget` Cast 경로의 `EnableLoading`에 `bIsEnable=false`를 명시한다.
- API 실패 원인은 `Subsystem_Network.LastError`에서 확인할 수 있다.

## 5. WBP_TabStash의 수동 저장 버튼

현재는 명시적인 저장 버튼으로 저장한다.

### 버튼

위치: `/Game/Blueprints/UI/WBP_TabStash` → Designer 오른쪽 위.
버튼 `BT_SaveInventory`와 텍스트 `저장`을 추가했다. `Is Variable`이 활성화되어 있다.

### 완료 이벤트 바인딩

`WBP_TabStash.BindFunc`의 기존 `OnInventoryChanged` 바인딩 다음, 성공 Return 전에 아래 순서로 연결했다.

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
      True  → Print String("Inventory saved")
      False → Print String(Error)
```

`Destruct`에도 동일 델리게이트의 `Unbind Event from OnSaveInventoryCompleted`가 연결되어 있다.
기존 인벤토리 변경 이벤트의 Unbind도 유지한다.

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
4. `저장` 클릭 → `Inventory saved` 확인.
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
POST /api/logout      같은 Header/Body. 저장 성공 후 사용한 토큰 폐기.
GET  /health/live     API 프로세스 확인
GET  /health/ready    선택된 MSSQL/SQLite 테이블 조회 확인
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
- 2026-11-20 실제 SQL Express에서 DB 생성, 로그인/조회/저장/재로그인, 전체 인벤토리 내용 유지와 이전 버전 HTTP 409 거절을 확인했다.
- BP 자산 수정: `WBP_Login`, `BP_ThirdPersonHUD`, `WBP_TabStash`. 관련 BP 17개를 원본 프로젝트에서 컴파일하여 오류 0/경고 0을 확인했다.
- 추가 HTTP 회귀 검사: 설치 상자 누락, 음수 레벨, 잘못된 슬롯, 상자 수량, 확장 상자의 장비 슬롯 중복 사용, 비설치 컨테이너의 잘못된 위치를 거절한다.
- 실제 API/MSSQL에 연결한 원본 프로젝트의 PIE 테스트 성공: 잘못된 비밀번호 → 로딩 해제 → 정상 로그인 → BPC에서 아이템 이동 → 저장 버튼의 클릭 이벤트 → 저장 완료/버튼 재활성화 → PIE 종료/재시작 → 재로그인 후 같은 GUID의 저장 좌표 복원. 테스트 후 원래 좌표로 복구하여 다시 저장했다.
- PIE는 NullRHI로 실행했다. BP 실행과 DB 왕복은 검증했으며 화면의 시각적인 배치는 별도로 확인해야 한다.
- 계정 시드 회귀 검사: 3개 추가 계정 생성, 스냅샷 유효성, 비밀번호 해시 확인, 중복 생성 방지, 재시드 시 기존 저장 내용/버전/비밀번호 유지 성공(EF InMemory).
- 실제 SQL Express의 세 계정에서 서로 다른 아이템 구성·소유 GUID·저장 격리와 계정 간 저장 거절을 `Test-AccountIsolation.ps1`로 확인했다.
- NullRHI PIE에서 세 계정 모두 실제 로그인 → 로비 초기화 → 계정별 레벨/컨테이너 9개/전체 그리드 아이템 30·26·32개/메인 아이템 2·3·8개와 컨테이너 위젯 생성을 확인했다.
- 실제 API 재시작 전후에도 기존 데모와 추가 계정 3개의 전체 응답 데이터/저장 버전이 동일하며 초기 시드로 덮어쓰지 않는 것을 확인했다.

HTTP 테스트 재실행:

```powershell
& 'C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/ThirdParty/DotNet/10.0/win-x64/dotnet.exe' run --project .\Server\Inventory.Api.Checks\Inventory.Api.Checks.csproj
```

실제 MSSQL 검증은 반드시 `Start-LocalApi.ps1`와 `Smoke-Test.ps1`로 별도 실행한다.
