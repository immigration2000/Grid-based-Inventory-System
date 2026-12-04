# 매칭 백엔드 — 현재 위치

활성 서버: C:\Users\user1\Documents\Github\DeltaForceServer
클라이언트: C:\Users\user1\Documents\Github\Before
기본 주소: http://127.0.0.1:5099/api

실행·종료는 DeltaForceServer 루트의 Start-Server.bat과 Stop-Server.bat을 사용한다. Before의 같은 파일과 Server/*.ps1도 새 서버로 전달한다.
Subsystem_Network의 StartMatching은 3인 리슨 대기열 `/raids/listen/reservations`에 참가한다. RefreshMatchingStatus는 `/raids/listen/current-match`를 조회하며 대기 중에는 2초 간격으로 자동 조회한다. 같은 맵의 서로 다른 3명이 모여 서버가 Ready를 반환하면 MatchingState가 Matched가 되고 OnMatchingReady(Entry)를 발생시킨다. BaseUrl은 그대로 유지한다.

## BP에서 입장 신호 받기

1. 로그인/로비 초기화 시 Get Game Instance Subsystem → Subsystem_Network → Bind Event to OnMatchingReady를 한 번 연결한다. StartMatching 호출 전에 바인딩한다.
2. 콜백의 Entry를 Break Matching Game Entry로 풀면 MatchId, MapId, HostPlayerId, PlayerIds(3명), CreatedAt, IsHost를 받는다. IsHost는 로그인한 본인 PlayerId와 호스트 ID를 비교해 C++에서 계산한다.
3. 이 콜백에서 사용자가 정한 레벨 이동/세션 연결을 실행한다. MapId는 서버의 논리 맵 ID(`beacon`)이므로 프로젝트의 실제 레벨 이름에 대응시킨다. C++는 OpenLevel, ClientTravel, ServerTravel을 자동 호출하지 않는다.
4. 멀티플레이 리슨 서버라면 호스트의 세션 생성·리슨 레벨 열기와 참가자의 같은 세션 접속을 BP에서 처리한다. 이 델리게이트는 매칭 확정 신호이며 호스트 주소나 온라인 세션 접속 완료를 뜻하지 않는다. MatchId를 같은 세션을 식별하는 키로 사용할 수 있다.
5. 위젯을 재생성했거나 레벨을 이동했다면 GetMatchingGameEntry의 반환값과 Entry로 현재 배정을 읽는다. 델리게이트는 현재 대기열 참가로 받은 새 MatchId마다 한 번 발생한다. 로그인 복구로 가져온 과거 배정은 조회할 수 있다.
6. Destruct에서 자신이 바인딩한 이벤트만 해제한다. UI가 오래된 FlipFlop 상태 대신 MatchingState와 OnMatchingStateChanged를 사용하도록 연결한다. Matched를 포함한 활성 예약을 끝내려면 CancelMatching을 호출하고 서버의 취소 확인을 기다린다.

서버가 Waiting이거나 잘못된 참가자 명단을 반환하면 입장 이벤트를 발생시키지 않는다. 취소 요청이 진행 중이거나 OnMatchingStateChanged 콜백에서 취소/로그인 초기화를 요청한 경우에도 뒤늦은 입장 이벤트를 억제한다. 매칭은 인벤토리와 Revision을 변경하지 않으며 아이템 반입 잠금·레이드 정산을 수행하지 않는다.

이전 클라이언트가 만든 개인 예약은 `/raids/current-entry`로 복구하며 3인 배정으로 간주하지 않는다. 로그인·새로고침에서는 이 예약을 유지한다. 같은 맵으로 StartMatching을 명시적으로 호출하면 개인 예약을 서버에서 취소한 뒤 새 3인 대기열에 참가한다. 취소 승인이 불확실하면 새 예약을 만들지 않고, 다시 시작할 때 서버 상태와 같은 취소 요청 ID로 복구한다. 도중에 CancelMatching을 요청하면 재참가하지 않는다. 다른 맵의 기존 예약은 자동 취소하지 않는다.

로그인에서 복구한 Ready는 입장 이벤트를 발생시키지 않는다. 같은 맵으로 Ready를 다시 누르면 이전 예약을 취소한 뒤 새 대기열에 참가한다. 로비에서 한 명 또는 두 명만 새로 참가하면 대기하고, 세 번째 참가로 새 매치가 할당되면 로비의 세션 생성·참가 흐름을 시작한다.

## 검증

`Server/Test-MatchingEntry.ps1`은 별도 MSSQL DB와 임시 포트의 서버에서 기존 인벤토리 회귀, 매칭 시작/취소, 3개 실제 Unreal 서브시스템의 공통 배정·호스트·중복 알림·취소 경쟁, 이전 개인 예약 또는 완료된 3인 배정에서 새 대기열로 들어가는 경우를 검사한다. 테스트 DB는 실행 후 제거한다. 열린 에디터를 사용 중일 때는 `-ClientProject <검증용 .uproject 절대 경로>`로 별도 빌드 검증이 가능하다.

실패 응답도 검증하려면 먼저 저장소 루트에서 `postman simulation run postman/simulations/matching-entry.sim.yaml --port 4517 --output ndjson --no-history`를 실행하고, 다른 터미널에서 `Server/Test-MatchingEntry.ps1 -SimulationBaseUrl http://127.0.0.1:4517/backend/api`를 실행한다. 실제 서브시스템을 HTTP 모의 서버에 연결해 같은 요청 키 재시도, 잘못된 Ready 차단, 503 이후 복구, 중복 입장 억제를 검증한다. 테스트 전용 BaseUrl 인자는 기본 설정 주소를 변경하지 않는다.
최신 계약은 ../DeltaForceServer/Contracts/OpenApi/backend.v1.json, 상세 연결 안내는 ../DeltaForceServer/Server/Matching.ko.md다.
Before/Saved/RestoreVerification/VerifyMatching.ps1은 새 서버의 빌드 결과를 사용해 임시 DB에서 클라이언트 연결을 검사한다.
