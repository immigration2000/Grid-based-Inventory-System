# 서버 위치 변경

활성 서버는 C:\Users\user1\Documents\Github\DeltaForceServer다.
실행·종료는 DeltaForceServer/Start-Server.bat 및 Stop-Server.bat을 사용한다. Before 루트의 같은 파일도 새 서버로 전달한다.
주소 http://127.0.0.1:5099/api와 DB DeltaForce_Development는 유지한다. 서버 재시작 후에는 다시 로그인한다.
Before/Server에는 시작·종료·검사 전달 스크립트만 있다. 중복 서버 구현과 이전 사용 문서는 Saved/ServerMigration에 보관했다.
서버 계약의 기준은 DeltaForceServer/Contracts다. 기존 Before/Contracts는 참고 스냅샷이다.
클라이언트 소스·블루프린트·InventoryV1Json은 이번 위치 전환에서 변경하지 않았다. 아이템 이동의 서버 명령 연결은 후속이다.
상세 안내: ../DeltaForceServer/README.md

현재 클라이언트 인벤토리 C++ 경로는 BackendInventoryJson→ItemManager Snapshot이며 InventoryV1Json은 제거했다. BP 연결은 BACKEND-BP-WIRING.ko.txt를 따른다.

