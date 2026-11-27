# DeltaForce 실행

Windows x64 클라이언트와 .NET 런타임/SQLite 라이브러리를 포함한 서버 묶음이다. `DeltaForce` 폴더 전체를 복사한다. SQL Server나 .NET SDK 설치가 필요하지 않다.

1. `Start-Server.bat` 실행. 서버 창을 열어 둔다.
2. `Start-Client.bat` 실행.
3. `test-player-001` / `test-player-002` / `test-player-003` 중 하나로 로그인한다. 공통 비밀번호는 `DevInventory!123`이다. 데모 `demo-player-001`도 유지한다.

로그아웃 버튼은 현재 아이템 상태를 저장한 후 로그인 화면으로 이동한다. 저장 실패 시 현재 화면과 인벤토리를 유지한다. 서버를 껐다 켜도 SQLite 파일에 저장한 상태를 다시 로드한다. 서버 종료는 `Ctrl+C`다.

## 다른 PC의 서버에 연결

서버 PC에서 서버 배치를 실행한 후 클라이언트 PC의 `ClientConnection.json`을 아래처럼 바꾼다.

```json
{ "BaseUrl": "http://192.168.0.10:9999/api" }
```

예시 IP를 서버 PC의 `ipconfig`에 표시되는 LAN IPv4 주소로 바꾼다. 서버 PC의 Windows 방화벽에서 개인 네트워크의 TCP 9999 인바운드 연결을 허용한다. 확인 주소는 `http://서버IP:9999/health/ready`이며 `Ready`, `SQLite`가 표시되어야 한다. 같은 PC에서 실행할 때는 기본 `127.0.0.1`을 유지한다.

## DB 보관과 이동

- DB 파일은 `Server/Data/Inventory.db`이며, 없으면 최초 실행 시 생성된다.
- 서버를 종료한 뒤 `Server/Data` 전체를 복사하면 저장 상태를 옮길 수 있다. 남아 있는 `-wal`, `-shm` 파일도 함께 옮긴다.
- 처음에는 포함된 초기 JSON으로 계정을 만든다. 기존 개발용 MSSQL 데이터는 자동 이전하지 않는다.
- 기존 계정은 서버 재실행이나 Seed JSON 수정만으로 초기화되지 않는다.
- `.exe` 하나만 분리하지 말고 Client/Server의 나머지 파일과 폴더 구조를 유지한다.
- `VCRUNTIME`/`MSVCP` 오류가 있으면 `Client/Engine/Extras/Redist/en-us/vc_redist.x64.exe`를 설치한다.

현재 클라이언트는 Development 패키지다. 서버 주소를 실행 시 INI 옵션으로 전달하며 Shipping으로 바꾸면 이 연결 방식도 다시 검증해야 한다. 로컬/LAN 개발 테스트용 묶음이다.
