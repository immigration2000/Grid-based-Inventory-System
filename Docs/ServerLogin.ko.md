# Subsystem_Server 로그인

`Subsystem_Server`의 로그인은 인증 token을 받으면 완료된다. 인벤토리·프로필 조회와 로비 초기화는 별도 단계다. 기본 BaseUrl은 `http://127.0.0.1:5099/api`다.

## 함수와 이벤트

| 항목 | 의미 |
| --- | --- |
| `LoginRequest(UserID, UserPW)` | 로그인 요청 시작. 반환값은 인증 결과가 아니라 전송 시작 여부다. |
| `OnLoginCompleted(bSuccess, Error)` | 시작한 요청의 최종 인증 결과. 성공 시 세션 정보가 먼저 저장된다. |
| `IsLoggedIn()` | 현재 로컬 token·플레이어 ID·만료 시각이 유효한지 확인한다. |
| `RequestLogout()` | 현재 Server 세션의 token을 서버에서 폐기한다. 인벤토리 저장이나 매칭 취소는 하지 않는다. |
| `OnLogoutCompleted(bSuccess, Error)` | 로그아웃 응답. 성공하면 로컬 세션이 먼저 정리된다. |
| `AuthorizeRequest(Request)` | C++ HTTP 요청에 현재 token의 Authorization 헤더를 붙인다. 세션이 유효하지 않으면 false다. |

로그인·로그아웃 함수가 false를 반환하면 요청이 시작되지 않았으므로 완료 이벤트는 발생하지 않는다. `LastError`로 원인을 확인한다. 이미 진행 중인 요청을 거절해도 기존 요청은 취소하지 않는다.

Blueprint에서 읽을 수 있는 상태는 `bIsRequestInFlight`, `LastError`, `LoggedInUserID`, `PlayerId`, `SessionExpiresAt`다. token은 private 메모리에 두고 비밀번호는 세션으로 보관하지 않는다. `IsLoggedIn()`만으로 서버 재시작에 따른 세션 폐기까지 확인할 수는 없다.

## Blueprint 연결

1. 로그인 위젯 Construct에서 `Get Game Instance Subsystem → Subsystem_Server`를 가져온다.
2. 자신의 이벤트를 `OnLoginCompleted`에 바인딩한다. 위젯 Destruct에서는 자신이 바인딩한 이벤트만 해제한다.
3. 로그인 버튼에서 ID·비밀번호를 `LoginRequest`에 전달한다.
4. 반환값이 true면 입력을 잠그고 로딩을 표시한다. false면 `LastError`를 표시한다. 기존 요청이 진행 중이면 로딩을 유지한다.
5. `OnLoginCompleted`에서 입력 잠금과 로딩을 해제한다. 실패면 Error를 표시하고, 성공이면 다음 데이터 조회 단계를 시작한다.

기존 `Subsystem_Network.TryLogin`을 호출하는 Blueprint는 자동으로 이 이벤트로 바뀌지 않는다. 새 로그인을 시험할 때는 Server의 함수와 이벤트를 한 쌍으로 사용한다.

## 요청과 내부 처리

```text
LoginRequest
  → 입력·중복 요청·기존 로그인 확인
  → JSON 직렬화
  → POST /auth/login
  → OnLoginResponse
  → HTTP 상태와 errorCode 확인
  → LoginResponse에서 JSON 필드 검사
  → 세션 저장
  → OnLoginCompleted
```

```json
{ "userId": "demo", "password": "1234" }
```

성공 응답의 `token`, `userId`, 유효한 `playerId`, 미래의 `expiresAt`을 모두 확인한 뒤 세션을 저장한다. HTTP 200이어도 필수 값이 잘못되면 `InvalidLoginResponse`다. 비밀번호나 응답 token을 로그에 출력하지 않는다.

## 실패 처리

- 전송 전 거절: `MissingCredentials`, `RequestAlreadyInFlight`, `AlreadyLoggedIn`.
- 요청 시작 실패: `RequestStartFailed`.
- 응답 실패: `ConnectionFailed`, 서버의 `InvalidCredentials` 등 errorCode, 또는 `HTTP_<상태 코드>`.
- 응답 구조 오류: `InvalidLoginResponse`, `InvalidLogoutResponse`.
- 로그아웃에 401이 오면 로컬 세션도 정리한다. 다른 통신 실패에는 세션을 유지해 로그아웃을 다시 시도할 수 있다.

종료 시 진행 중인 요청은 콜백을 해제하고 취소한다. 종료 중 비동기 로그아웃 성공을 보장하지 않으므로, 정상 로그아웃이 필요하면 화면에서 응답을 받은 뒤 이동한다.

## 이전 범위

현재 기존 `Subsystem_Network`의 로그인·인벤토리·매칭 구현은 유지한다. 이 단계는 Server 로그인 API를 독립적으로 준비하는 범위이며, Network의 token은 아직 Server와 공유되지 않는다. Network가 인증 요청을 Server에 위임하도록 연결하는 작업과 플레이어 데이터 조회는 후속이다. 기존 로그인과 새 로그인을 한 흐름에서 동시에 호출하지 않는다.

UFUNCTION과 프로퍼티를 변경했으므로 사용 중인 에디터를 저장 후 종료하고 프로젝트를 빌드한 뒤 다시 열어 새 Blueprint 노드를 반영한다. 새 C++ 파일을 추가하면 IDE 프로젝트 파일도 재생성한다.

## 검증

`GridInventory.Server.LoginInput`은 입력 거절과 비로그인 상태를 확인한다. `GridInventory.Server.LoginLive`는 아래 실행 인자를 지정했을 때 실제 API에서 잘못된 비밀번호 → 정상 로그인 → 중복 요청 거절 → 별도 인증 조회 → 로그아웃을 확인한다.

```text
-ServerLoginTestBaseUrl=http://127.0.0.1:5099/api
-ExecCmds="Automation RunTests GridInventory.Server"
-TestExit="Automation Test Queue Empty"
```

실제 API에는 `demo / 1234` 계정이 필요하다. 테스트는 인벤토리 변경·매칭 예약을 수행하지 않는다.
