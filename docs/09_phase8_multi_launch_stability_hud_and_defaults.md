# Phase 8 멀티 런치 레이스/에러 수정, 기본 설정 개편 및 단일 창 분할 HUD / log1..N 저장 기록

## 1. 작업 내용 및 설계 의도

1. **멀티 런치 `lib/jvm.cfg` 및 동시 다운로드 레이스 근본 해결**
   - **원인 분석**: 기존 `dist\MortalLauncher-Portable\logs\mortallauncher-0.log` 및 사용자 스크린샷 분석 결과, 다수 세션 동시 실행 시 `ManifestDownloadTask`가 알파벳순(`bin/javaw.exe`가 `lib/jvm.cfg`보다 먼저)으로 동일 대상 폴더에 직접 파일을 내려받는 도중 `AutoInstallJava`가 `bin/javaw.exe` 존재만 확인하고 완료로 오판(약 27% 진행 시점)해 5개 세션이 동시에 `JavaCheck.jar`를 호출하면서 `Error: could not open '...\lib\jvm.cfg'` 팝업과 `FS::deletePath` 파일 잠금 충돌이 연쇄 발생함을 확인했다.
   - **직렬 준비 게이트 ([LaunchPrepGate.h](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/launch/LaunchPrepGate.h), [LaunchPrepGate.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/launch/LaunchPrepGate.cpp), [Application.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/Application.cpp), [LaunchController.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/LaunchController.cpp))**:
     - `Application` 전역에 `LaunchPrepGate`를 두고 `LaunchController::launchInstance()`에서 `LaunchPrepWaitStep`을 실행 전 단계로 삽입해 메타 로드, Java 설치/검증, 라이브러리/에셋 다운로드 등 공용 파일 준비가 한 번에 1개 세션씩만 FIFO로 실행되도록 직렬화했다.
     - 1번 세션이 `readyForLaunch()` 또는 `finished`를 방출하는 즉시 다음 세션이 잠금을 넘겨받으며, 2~N번 세션은 이미 캐시된 Java/라이브러리/에셋을 재사용하므로 레이스 없이 연속 기동된다.
     - 실행 중 다른 세션이 settings를 갱신할 때 덮어쓰지 않도록 `m_instance->launchTasks().isEmpty()`일 때만 `reloadSettings()`를 수행하게 보완하고, `m_parentWidget`을 `QPointer<QWidget>`으로 변경해 창 닫힘 시 댕글링 포인터를 방지했다.
   - **원자적 Java 스테이징 설치 및 무결성 검증 ([AutoInstallJava.h](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/minecraft/launch/AutoInstallJava.h), [AutoInstallJava.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/minecraft/launch/AutoInstallJava.cpp))**:
     - `AutoInstallJava::isJavaRuntimeComplete()`를 추가해 실행 파일(`bin/javaw.exe`)뿐 아니라 `.mortal_downloading` 부재, `.mortal_complete` 마커 또는 `lib/.../jvm.cfg` (`jre/lib/.../jvm.cfg`, `release`) 존재를 검증해 미완성 JRE가 `CheckJava`로 넘어가는 것을 차단했다.
     - 다운로드/압축 해제는 `.staging-<javaName>-<uuid>` 임시 폴더에서 수행하고, 완료 검증과 `.mortal_complete` 기록 후에만 최종 경로로 원자적 교체하며, 실패/중단 시 임시 폴더만 정리해 기존 정상 Java를 삭제하지 않도록 수정했다.

2. **세션 번호 충돌/덮어쓰기 방지 ([BaseInstance.h](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/BaseInstance.h), [BaseInstance.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/BaseInstance.cpp), [Application.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/Application.cpp))**
   - **문제 발견**: 라이브 8세션 테스트 중 초기 세션이 종료될 때 `runningSessionCount() == 0` 조건으로 `allocateSessionIndex()`가 `1`로 초기화되면서 뒤늦게 시작된 `#6~#8` 세션이 다시 `#1`을 배정받아 `log1.log`를 덮어쓰는 현상을 발견해 수정했다.
   - **개선**: 열린/보존 중인 `m_launchTasks`가 남아 있는 동안에는 `sessionIndex`가 중복되지 않도록 기존 최대 번호 이후 값을 단조 증가 할당하고(`maxFinishedHistory`도 `16`으로 확대), 새 실행 시작 시(`!isRunning()`이고 컨트롤러가 없을 때) `clearFinishedLaunchTasks()`로 이전 종료 패널을 정리해 새 배치마다 `#1..#N` (`log1.log..logN.log`)이 겹치지 않도록 보장했다.

3. **단일 창 터미널 분할 HUD 및 `log1..N` 파일 저장 ([LogPage.h](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/pages/instance/LogPage.h), [LogPage.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/pages/instance/LogPage.cpp), [LogPage.ui](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/pages/instance/LogPage.ui), [LaunchTask.h](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/launch/LaunchTask.h), [LaunchTask.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/launch/LaunchTask.cpp), [InstanceWindow.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/InstanceWindow.cpp))**
   - **단일 창 유지**: 여러 로그 창을 띄우지 않고 하나의 `InstanceWindow` -> `LogPage` 내부에서 `QStackedWidget`과 중첩 `QSplitter`(행/열 모두 마우스 드래그로 크기 조절 가능)를 이용해 1~16개 세션을 터미널 멀티플렉서처럼 동시 분할 표시한다(`2`세션 `1x2`, `4`세션 `2x2`, `6`세션 `2x3`, `8`세션 `2x4`, `9..16`세션 균등 격자).
   - **세션 패널 조작**: `SessionLogPane`마다 포커스 시안 하이라이트 테두리, `log<N>: <Account>`, 상태(`RUN`/`OK`/`END`), `Save`, `Zoom`(탭 확대 전환), `Kill`/`X`(실행 중/종료 상태에 맞춰 상호 배타 노출) 버튼을 두고, 상단 `Split HUD` / `Tab View` 토글로 자유롭게 전환한다. 2세션 이상 실행 시 자동으로 `Split HUD`가 활성화되고 창 크기도 최소 `1180x740` 이상으로 자동 확장된다. 또한 `InstanceWindow` 생성 시 존재하던 `QLayout` 부모 지정 경고(`new QHBoxLayout(this)` -> `new QHBoxLayout()`)를 제거했다.
   - **`log1.log`, `log2.log`, ... 저장**: `AutoSaveSessionLogs` 기본 설정(`true`)을 `Application`과 `BaseInstance` 오버라이드에 등록해 실행 중(1초 디바운스)과 종료/실패/중단 시 `<instanceRoot>/logs/log<N>.log`로 자동 기록하며, 툴바의 `Save log1..N` 버튼과 패널별 `Save` 버튼으로 원하는 폴더/경로에 일괄 또는 개별 저장할 수 있다.

4. **런처 및 마인크래프트 기본값 개편 ([CMakeLists.txt](file:///c:/Users/Moon/Desktop/Mortal_Launcher/CMakeLists.txt), [IconList.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/icons/IconList.cpp), [mortal.svg](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/resources/multimc/scalable/instances/mortal.svg), [multimc.qrc](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/resources/multimc/multimc.qrc), [MainWindow.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/MainWindow.cpp), [JavaWizardPage.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/setupwizard/JavaWizardPage.cpp), [MultiLaunchDialog.h](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/dialogs/MultiLaunchDialog.h), [MultiLaunchDialog.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/dialogs/MultiLaunchDialog.cpp), [MinecraftInstance.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/minecraft/MinecraftInstance.cpp))**
   - 기본 인스턴스 아이콘 매핑을 `grass`에서 새로 추가한 `mortal` 아이콘(`scalable/instances/mortal.svg`)으로 변경했다(`grass`는 아이콘 선택 목록에서 계속 선택 가능).
   - 기본 `Launcher_NEWS_RSS_URL` 및 `Launcher_NEWS_OPEN_URL`을 비워 외부 Prism Launcher 릴리즈 배너가 툴바에 표시되지 않게 하고, `Mortal Launcher Multi-Session Ready | Right-click an instance for Multi-Launch` 안내가 표시되도록 수정했다. 초기 마법사(`JavaWizardPage`)의 잔존 `Prism Launcher` 문구도 `%1`(`BuildConfig.LAUNCHER_DISPLAYNAME`)로 교체했다.
   - 글로벌 기본값을 `ShowConsole = true`, `AutoSaveSessionLogs = true`, `MinecraftWinWidth = 1280`, `MinecraftWinHeight = 720`으로 변경하고, `MultiLaunchDialog`에 `Window size` 프리셋(`Instance Default`, `Compact Multi (640x360)`, `Classic (854x480)`, `HD (1280x720)`) 및 `Launch interval` 기본값 `400 ms`를 적용해 다중 실행 시 창 크기 선택이 가능하도록 했다.

5. **테스트 보강 ([MultiSession_test.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/tests/MultiSession_test.cpp), [MultiLaunchDialog_test.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/tests/MultiLaunchDialog_test.cpp), [SplitLogHud_test.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/tests/SplitLogHud_test.cpp), [tests/CMakeLists.txt](file:///c:/Users/Moon/Desktop/Mortal_Launcher/tests/CMakeLists.txt))**
   - `LaunchPrepGate` 8세션 FIFO 직렬화, `AutoInstallJava::isJavaRuntimeComplete()` 부분 JRE(`lib/jvm.cfg` 누락) 탐지, `log1..N` 자동 저장, 8패널 분할 그리드 및 UI 토글, `MultiLaunchDialog` 창 크기 프리셋 테스트를 추가했다.

## 2. 빌드 및 실제 PC 검증 결과

1. **자동화 단위/위젯 테스트 (Debug & Release)**
   - Debug `ctest --test-dir build -C Debug --output-on-failure -E FileSystem`: **23/23 통과** (`100% passed, 0 failed`, `7.97 sec`, `MultiSession`, `MultiLaunchDialog`, `SplitLogHud` 포함)
   - Release `ctest --test-dir build -C Release --output-on-failure -E FileSystem`: **23/23 통과** (`100% passed, 0 failed`, `4.51 sec`)
   - Release `FileSystem.exe` 비-UAC 11개 테스트(`test_junction_and_overlay_cleanup` 포함) 통과 확인
2. **Release 패키징 (`dist_verify`, 기존 실행 중이던 `dist\MortalLauncher-Portable` PID `23908` 잠금 회피)**
   - `scripts\package.ps1 -BuildType Release -EnablePortable -EnableUpx -OutputDir dist_verify` 성공:
     - `dist_verify\MortalLauncher-Setup.exe` (`19,678,623 bytes`)
     - `dist_verify\MortalLauncher-Portable.zip` (`19,384,181 bytes`), `dist_verify\MortalLauncher-Portable\`
     - `dist_verify\SHA256SUMS.txt` (`190 bytes`)
3. **실제 Windows PC 8세션 E2E 및 부분 JRE 회귀 검증 (`dist_verify\MortalLauncher-Portable\mortallauncher.exe`)**
   - 격리된 `--dir` 프로필에서 실제 컴파일한 `dummy-client-1.0.jar` (`NewLaunch.jar` + `javaw.exe` 21.0.7 구동)과 `Multi-Launch` UI로 8세션 동시 실행 검증:
     - 콘솔 창 개수: **1개** (`Console window for LiveMultiTest (8 running)`)
     - 동시 구동된 실제 `javaw.exe` 자식 프로세스 최대 수: **8개**
     - `Java Virtual Machine Launcher` 팝업 **0회**, `QLayout` 경고 **0회**
     - 2x4 분할 HUD 캡처(`1196 x 779`), 메인 화면(`mortal` 기본 아이콘 및 배너 확인), `MultiLaunchDialog` 화면 육안 확인
     - `<instanceRoot>/logs/log1.log` ~ `log8.log` 모두 `[MortalSim] BOOTED`, `sharedModExists=true`, `optionsExists=true`, `tick=1/8..8/8 ACTIVE`, `SHUTDOWN_CLEAN`, `Process exited with code 0`으로 정상 기록 확인 및 `.sessions` 오버레이 자동 정리 확인
   - 부분 JRE(`bin/javaw.exe`만 있고 `lib/jvm.cfg` 누락) 시뮬레이션 실행에서 `Java Virtual Machine Launcher` 에러 팝업 0회 발생 확인

## 3. 보안 및 추가 확인 사항 점검

1. **기존 `dist` 폴더 잠금 상태**: 사용자가 이전에 실행해 둔 `dist\MortalLauncher-Portable\mortallauncher.exe`(PID `23908`)가 파일 잠금을 유지하고 있어 이번 검증 빌드는 `dist_verify\`에 생성되었다. `dist\` 폴더를 최신본으로 덮어쓰려면 기존 창/프로세스를 종료한 뒤 `package.ps1`을 다시 실행하거나 `dist_verify\` 파일을 사용하면 된다.
2. **오프라인/데모 계정 및 소유권 정책 유지**: `MinecraftAccount::ownsMinecraft()` 및 인증/소유권 검사는 우회하지 않았으며, 계정 미등록 시에는 Demo 모드로 1~16개 세션을 실행한다(Offline 모드는 정품 MSA 계정이 있을 때 오프라인 세션 생성용으로 동작).
3. **로컬 Java 스테이징 정리**: 비정상 종료 등으로 `.staging-*` 폴더가 `java/` 아래 남았더라도 재실행 시 영향을 주지 않으나, 디스크 정리 기능이나 일정 시간 초과 스테이징 자동 제거는 추후 보완 여지가 있다.
4. **GPG 서명 미포함**: 비대화형 빌드이므로 `-EnableGpgSign` 없이 패키징했다.
