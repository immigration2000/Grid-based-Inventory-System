# Subsystem_Server 생성 이전 + Network 매칭 통합 복원본

- 기준 커밋: 925ad506cbb60c7631b09bf346950f62ffccd5ff
- 기준 시각: 2026-11-27 11:33:16 (한국 시각)
- 복원 위치: C:\Users\user1\Documents\Github\Before
- 브랜치: codex/before-server-with-network-matching

Subsystem_Server.h/.cpp가 존재하지 않던 버전으로 프로젝트를 복원했다.
콘텐츠/블루프린트/기존 UI는 이 기준 커밋의 파일을 그대로 사용한다.

사용자 요청에 따라 9ba1972의 매칭 기능만 필요한 지원 코드와 함께 추가했다.
매칭에 필요한 M1 인증 및 인벤토리 조회 변환 코드, 상태 열거형/예약 구조체, 관련 검사를 포함한다.
기본 BaseUrl은 http://127.0.0.1:5099/api로 유지했다.

## 매칭 코드 위치

Source/GridInventorySystem/Subsystem/Subsystem_Network.h/.cpp 안에 선언과 구현이 모두 있다.
Subsystem_Matching.cpp 또는 별도 매칭 Subsystem 클래스는 없다.

- StartMatching(MapId): 예약 시작. 빈 MapId는 beacon을 사용한다.
- CancelMatching(): 예약 취소. 시작 응답이 아직 없어도 같은 요청을 복구한 후 취소한다.
- RefreshMatchingStatus(): 서버의 현재 예약 상태 조회.
- MatchingState, bHasMatchingStatus, CurrentMatching, LastMatchingError: 조회할 상태.
- OnMatchingStateChanged: 상태를 반영한 뒤 발생하는 Blueprint 이벤트.

이전 UI 그래프는 그대로이므로 원하는 버튼과 화면 갱신을 위 함수/이벤트에 연결하면 된다.
매칭 예약은 전용 레이드 서버 배정이나 레이드 입장 완료를 의미하지 않는다.

기존 Grid-based-Inventory-System 프로젝트는 수정하지 않았다.
SQL 데이터베이스 및 실행 중인 서버 상태는 Git 복원 범위에 포함되지 않는다.
이전 9ba1972 복원본은 Git의 codex/before-subsystem-server 브랜치에 남아 있다.

## 수정본 검증

- Subsystem_Server.h/.cpp 및 Subsystem_Matching.cpp 없음.
- 콘텐츠/블루프린트는 925ad50과 동일함을 확인.
- UE 5.8 Editor 빌드 성공.
- 로컬 인벤토리/데이터 변환 9개 + 실제 서버 MatchingLive 1개: 10/10 성공.
- 실제 서버 검사는 임시 MSSQL DB/별도 포트로 격리해 실행한 뒤 정리했다.
- IDE 프로젝트/필터 재생성 완료. 제거한 파일 참조 0, Subsystem_Network 등록 확인.
- 매칭은 별도 M1 API 서버가 필요하다. 기존 Before/Server는 기준 커밋의 예전 저장 서버다.

## M1 서버 이전
현재 Before/Server는 M1 백엔드로 교체됐다. 위의 예전 저장 서버 설명은 복원 당시 기록이다. 이전 서버는 Saved/ServerMigration/20261201_190028/LegacyServer에 보존했다. 실행 방법은 SERVER-MIGRATION.ko.md를 따른다.


## 현재 활성 서버
서버 개발과 실행은 ../DeltaForceServer로 분리했다. Before/Server는 전달 스크립트만 유지하며 이전 구현은 Saved/ServerMigration에 보관했다. SERVER-MIGRATION.ko.md를 따른다.

