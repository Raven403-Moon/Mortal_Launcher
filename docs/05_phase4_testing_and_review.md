# Phase 4 검증 결과 및 보안/문제점 점검 보고서

## 1. 최종 코드 수정 이후 검증 결과

최종 코드 수정(`MainWindow.cpp`, `InstanceWindow.cpp`, `.gitignore`, `README.md`) 이후 재빌드 및 실행한 검증 결과는 다음과 같다.

1. Debug 전체 빌드 (`cmake --build --preset windows_msvc --config Debug`)
   - `Launcher_logic`, `mortallauncher.exe`, `mortallauncher_filelink.exe`, `MultiSession.exe`를 포함한 전체 27개 incremental 타깃이 `/W4 /WX` 경고 오류 없이 0 에러로 컴파일 및 링크되었다.
2. `FileSystem.exe` 비(non)-UAC 세부 테스트 (`-o final_fs_test.txt,txt`)
   - `test_junction_and_overlay_cleanup`를 포함한 25개 테스트 통과 (`25 passed, 0 failed, 0 skipped`).
   - 참고: Windows 일반 권한에서 `FS::create_link`는 `mortallauncher_filelink.exe` UAC 프롬프트를 띄우므로, UAC가 필요한 `test_link*` 항목은 비대화형 셸에서 제외하고 정션 생성(`FS::createJunction`) 및 안전 정리(`FS::removeSessionOverlay`)를 별도로 집중 검증했다.
3. `MultiSession.exe` 다중 세션 단위 테스트 (`tests/MultiSession_test.cpp`)
   - `test_baseInstanceSessionTracking`, `test_playtimeRefCounting`, `test_prepareSessionOverlayIsolationAndCleanup` 포함 `5 passed, 0 failed, 0 skipped` 통과.
   - 두 세션 동시 실행 시 플레이타임 중복/조기 저장 방지, 1차 세션 종료 시 2차 오버레이 유지 및 primary 슬롯 재개방, `PrepareSessionOverlay`의 NTFS 정션 공유 + 독립 `options.txt`/`config/` 복사(`*.lock` 제외) + 종료 시 임시 폴더 자동 삭제 및 마스터 파일 보존을 확인했다.
4. `ctest` 전체 스위트 (`ctest --preset windows_msvc --build-config Debug -E "^FileSystem$" --output-on-failure`)
   - 새로 추가한 `MultiSession` 테스트를 포함해 `21/21` (`100% passed, 0 failed`) 통과.
5. 실제 `mortallauncher.exe` 바이너리 GUI 구동 검증 (`--dir <scratch/live_run> --alive`)
   - GUI 프로세스 정상 기동 (`WINDOW_TITLE=Mortal Launcher Quick Setup - Mortal Launcher 11.1.1`), `live.check` 파일 생성, 로그(`logs/MortalLauncher-0.log`) 기록 확인.
   - 기존 `%APPDATA%\PrismLauncher` 폴더의 `LastWriteTimeUtc`가 실행 전후 동일해 사용자 기존 데이터가 전혀 변경되지 않음을 확인했다.
   - 제한 사항: 격리된 테스트 환경에 실제 Microsoft 정품 인증 계정 및 다운로드된 Minecraft 에셋이 없어 실제 Minecraft 게임 창 N개를 동시에 띄운 로그인/인게임 플레이 검증은 아직 수행하지 않았다.

## 2. 보안 및 구조적 보완 사항 점검 (`GEMINI.md` 규칙 10)

코드 작성 이후 보안, 안정성, 운영 관점에서 추가로 보완이 필요하거나 주의해야 할 지점은 다음과 같다.

1. API 키 및 재배포 정책 (`CMakeLists.txt`)
   - 현재 `CMakeLists.txt`의 `Launcher_MSA_CLIENT_ID`와 `Launcher_CURSEFORGE_API_KEY`가 업스트림 Prism Launcher 기본값 그대로다.
   - 개인 로컬 테스트가 아닌 공개 빌드/재배포를 진행할 경우, Prism Launcher 정책 및 CurseForge 약관에 따라 본인이 발급받은 키로 교체하거나 빈 문자열(`""`)로 비활성화해야 한다.
   - `.env` 및 `secrets/`는 `.gitignore`에 포함되도록 반영했으나, 추후 로컬 `accounts.json` 파일 역시 인증 토큰이 포함되므로 커밋 대상에서 철저히 배제해야 한다.
2. Windows 파일 잠금 및 동시 쓰기 충돌 위험
   - Java/Minecraft가 실행되는 동안 정션으로 연결된 `mods/*.jar` 파일에는 Windows 파일 읽기 잠금이 걸린다. 모든 세션이 종료되기 전에 모드를 삭제하거나 덮어쓰면 실패한다.
   - `saves/` 역시 정션으로 공유되므로 두 세션이 동일한 싱글플레이 월드에 동시 접속하면 Minecraft의 `session.lock` 충돌로 한쪽이 크래시하거나 월드가 손상될 수 있다. 동시 실행은 멀티플레이 서버, 별개 월드, 또는 테스트 목적에 적합하다.
3. Mojang 정품 세션(`online-mode=true`)의 동일 계정 제한
   - 런처는 동일 계정으로 여러 세션을 경고 없이 즉시 실행하도록 허용하지만, Mojang 인증 서버와 `online-mode=true` 서버는 동일 UUID의 동시 세션을 허용하지 않고 중복 로그인을 차단한다. 여러 캐릭터 동시 접속에는 서로 다른 Microsoft 계정 조합이 필요하다.
4. 비-NTFS 볼륨 폴백 시 디스크/시간 비용 및 잔여 파일
   - FAT32/exFAT 등 NTFS 정션을 지원하지 않는 드라이브에서는 `PrepareSessionOverlay::linkOrCopyDirectory()`가 전체 디렉터리 복사 폴백을 수행한다. 대형 모드팩에서는 디스크 용량 소모와 실행 지연이 커지므로 NTFS 사용 여부 사전 안내 경고를 UI에 추가할 여지가 있다.
5. `MultiLaunchDialog` 대량 실행 안전 상한
   - 현재 계정당 1~16개 실행(`copiesPerAccount`) 및 `0~5000ms` 간격 설정만 있어, 다수 계정에 큰 복제 수를 지정하면 시스템 RAM/CPU 고갈 위험이 있다. 총 예상 메모리(`MaxMemAlloc * 총 세션 수`)를 계산해 가용 메모리 초과 경고를 띄우는 보완이 권장된다.
6. 실제 배포 패키징(`windeployqt` 및 Release 빌드)
   - 현재 검증한 바이너리는 `build\Debug\mortallauncher.exe`이며 실행 시 Qt `6.10.2` DLL 경로가 필요하다. 최종 배포 전 `--config Release` 빌드와 `cmake --install`(또는 `windeployqt`) 검증을 추가로 수행해야 한다.
