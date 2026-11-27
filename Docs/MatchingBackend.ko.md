# 기능 클라이언트 매칭 연결

서버/상세 연결 지침: `C:\Users\user1\Documents\Github\DeltaForce_CPP\Server\Matching.ko.md`.

`Get Game Instance Subsystem → Subsystem_Network`에서 다음 노드를 사용한다.

- Construct에서 `Get Game Instance Subsystem (Subsystem_Network)`의 `OnMatchingStateChanged(State, Reservation, Error)`를 바인딩한다. 이벤트의 State와 최초 표시 때 읽는 `MatchingState`를 같은 `Switch on EMatchingState` 처리 함수에 연결한다. 버튼·문구·대기 애니메이션은 그 함수에서 갱신한다.
- `Has Matching Status`가 false면 첫 서버 조회 대기 상태다. true가 되면 빈 예약도 서버가 확인한 상태로 볼 수 있다. 이벤트가 오기 전에 상태·예약·오류가 함께 저장된다.
- 버튼 클릭은 현재 상태를 읽어 Idle이면 `StartMatching("beacon")`, Requesting 또는 Matching이면 `CancelMatching`에 연결한다. Canceling에서는 완료를 기다리고, Error가 있고 `IsMatchingRequestInFlight`가 false일 때 취소 재시도를 허용한다.
- `RefreshMatchingStatus`는 수동 재동기화다. 정상 대기 중 2초 polling과 로그인 후 기존 예약 복구는 Subsystem이 처리한다.

현재 `WBP_Lobby.WBP_Ready_1.OnClickedReady`의 FlipFlop은 애니메이션만 제어한다. 서버 이벤트를 기준으로 표시를 갱신하고 Destruct에서 자신이 바인딩한 이벤트만 해제한다. 이번 변경은 C++ 함수/API 제공 범위이며 사용자가 편집 중인 WBP 그래프는 직접 변경하지 않았다.

함수는 `Source/GridInventorySystem/Subsystem/Subsystem_Matching.cpp`, 노출 선언은 `Subsystem_Network.h`, 반환 구조는 DataStruct.h의 `FMatchingReservation`이다. 기존 `EMatchingState` 값을 유지했다. DataStruct.h는 원래 인코딩을 유지하여 ASCII 구조체만 삽입했다.

서버 BaseUrl은 `http://127.0.0.1:5099/api`이고 demo/demo2 비밀번호는 1234다. Reserved 성공은 Matching이며 실제 DS가 준비됐다는 뜻은 아니다. 서버의 취소 확인 후 Idle이 된다. timeout/5xx에서는 키와 의도를 보존하므로 동일 버튼을 통해 안전하게 재시도한다.

UE Editor 빌드 및 GridInventory.Network 5개 테스트를 통과했다. MatchingLive는 실제 API로 로그인 → 시작 직후 취소 → 재시작 → 조회 → 취소 → 로그아웃을 검증한다. 실행 인자: `-MatchingTestBaseUrl=http://127.0.0.1:5099/api`.

새 Blueprint 프로퍼티 반영을 위해 에디터를 재시작한다. 소스 변경에는 이전 로그인 연동 작업과 기존 사용자 작업도 포함되어 있으므로 전체 초기화/일괄 커밋을 하지 않는다.
