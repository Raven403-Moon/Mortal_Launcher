# Phase 3 구현 기록: 다중 세션 실행 코어 및 UI 통합

## 1. 작업 내용 및 변경 의도

### 1.1 세션 오버레이 파일시스템 및 자동 정리 (`FileSystem`, `PrepareSessionOverlay`)
- `launcher/FileSystem.h`, `launcher/FileSystem.cpp`
  - `FS::isJunction()`, `FS::createJunction()`, `FS::removeJunction()`, `FS::removeSessionOverlay()`를 구현했다.
  - Windows에서는 `CreateFileW` + `DeviceIoControl(FSCTL_SET_REPARSE_POINT, IO_REPARSE_TAG_MOUNT_POINT)`로 UAC 권한 상승 없이 NTFS 디렉터리 정션을 생성한다. 일반 관리자 심볼릭 링크(`mortallauncher_filelink.exe`)를 쓰지 않기 때문에 사용자 확인 창 없이 즉각 다중 세션 폴더를 구성할 수 있다.
  - `FS::removeSessionOverlay()`는 디렉터리 순회 전 `FILE_ATTRIBUTE_REPARSE_POINT`를 먼저 검사하여 정션 자체만 `RemoveDirectoryW`로 끊고, 정션이 가리키는 원본 인스턴스의 `mods/`, `saves/`, `resourcepacks/`, `shaderpacks/` 등 마스터 데이터는 절대 삭제하지 않도록 방어했다.
- `launcher/minecraft/launch/PrepareSessionOverlay.h`, `launcher/minecraft/launch/PrepareSessionOverlay.cpp`
  - 2번째 이후(보조 오버레이) 세션이 시작될 때 `<instanceRoot>/.sessions/<sessionId>/` 및 `<sessionId>_natives/`를 생성한다.
  - `mods`, `coremods`, `nilmods`, `resourcepacks`, `texturepacks`, `shaderpacks`, `datapacks`, `resources`, `screenshots`, `saves`는 마스터 인스턴스와 실시간 공유되도록 NTFS 정션(미지원 환경에서는 복사 폴백)으로 연결한다.
  - `options.txt`, `optionsof.txt`, `optionsshaders.txt`, `servers.dat`와 `config/`, `defaultconfigs/`(`*.lock` 제외)는 세션 시작 시점에 마스터에서 복사해 독립 유지함으로써, 부계정 창마다 창 크기/음량 등 로컬 설정이 서로 덮어쓰이지 않게 한다.
  - `finalize()`에서 세션 종료 시 임시 오버레이 및 네이티브 폴더를 자동 삭제하며, 파일 핸들 해제가 잠깐 지연되는 경우를 대비해 `QTimer::singleShot(500, ...)` 재시도를 둔다. 또한 헤드리스 단위 테스트에서도 안전하도록 `APPLICATION_DYN` null 가드를 적용했다.

### 1.2 다중 세션 코어 (`LaunchTask`, `BaseInstance`, `LaunchStep` 전반)
- `launcher/launch/LaunchTask.h`, `launcher/launch/LaunchTask.cpp`
  - 각 실행 세션에 `sessionId`, `sessionIndex`, `accountDisplayName`, `isOverlaySession`, `effectiveGameRoot`, `effectiveNativePath` 메타데이터와 `sessionStateChanged()` 시그널을 추가했다.
  - `effectiveGameRoot()`, `effectiveBinRoot()`, `effectiveNativePath()`, `effectiveResourcesDir()`, `effectiveEnvironment()`, `effectiveLaunchEnvironment()`를 통해 오버레이 세션이 마스터 경로가 아닌 세션 전용 경로(`INST_MC_DIR` 포함)를 사용하도록 라우팅했다.
- `launcher/BaseInstance.h`, `launcher/BaseInstance.cpp`
  - 단일 `m_launchProcess`를 `std::vector<std::unique_ptr<LaunchTask>> m_launchTasks`로 교체(종료 이력은 최대 8개 유지)하고 `runningSessionCount()`, `hasPrimarySessionActive()`, `allocateSessionIndex()`, `addLaunchTask()`, `onLaunchSessionFinished()`, `removeFinishedLaunchTask()`를 추가했다.
  - `canLaunch()`가 `!hasVersionBroken()`만 반환하도록 변경해 인스턴스 실행 중 추가 실행을 허용했고, `setMinecraftRunning(bool)`에 `m_runningMinecraftCount` 참조 카운팅을 도입해 동시 세션 중 플레이타임 중복/조기 정산을 막았다.
- `launcher/minecraft/launch/{CreateGameFolders,ExtractNatives,ModMinecraftJar,ReconstructAssets,LauncherPartLaunch}.cpp` 및 `launcher/launch/steps/{PreLaunchCommand,PostLaunchCommand}.cpp`
  - 모든 런치 단계가 `m_instance->gameRoot()`/`getNativePath()` 대신 `LaunchTask::effective*()`를 참조하도록 수정해, 동시 종료 시 다른 세션의 `natives/`나 `bin/minecraft.jar`가 삭제되지 않게 했다.
- `launcher/minecraft/MinecraftInstance.h`, `launcher/minecraft/MinecraftInstance.cpp`
  - `createLaunchTask()`가 `hasPrimarySessionActive()`를 확인하여 첫 활성 슬롯은 `primary`, 추가 세션은 `.sessions/<sessionId>` 오버레이로 배정한다. 실행 중인 세션이 없을 때는 남아 있던 고아 `.sessions/` 폴더를 시작 전 청소한다.
  - `getClassPath()`, `processMinecraftArgs()`, `createLaunchScript()`, `makeProfileVarMapping()`이 오버레이 경로를 반영하도록 확장했고, 게임 창 제목에 `[#<index> - <account>]` 라벨을 붙여 창 구분이 쉽도록 했다.
  - `getStatusbarDescription()`에 실행 중 세션 수를 표시하고, `populateLaunchMenu()`에 `Launch with Account` 하위 메뉴와 `Multi-Account Launch...` 액션을 추가했다.

### 1.3 다중 런치 컨트롤러 및 UI (`Application`, `LaunchController`, `MultiLaunchDialog`, `LogPage`, `MainWindow`, `InstanceWindow`, `InstanceDelegate`)
- `launcher/Application.h`, `launcher/Application.cpp`, `launcher/LaunchController.h`, `launcher/LaunchController.cpp`
  - `InstanceXtras`가 `std::vector<std::unique_ptr<LaunchController>> controllers`를 보유하며, `launchMultiple()`이 선택된 계정 목록과 계정당 복제 수(`copiesPerAccount`), 실행 간격(`staggerDelayMs`, 기본 800ms)을 바탕으로 `QTimer::singleShot` 큐로 순차 실행한다.
  - 동일 계정 중복 실행 시 별도 경고 없이 즉시 다중 세션을 시작하며, `kill()`은 2개 이상 실행 중일 때 한 번의 확인 창으로 일괄 종료하고 `killSession()`은 선택한 세션만 개별 종료한다.
  - 프로그램 시작 시 `performMainStartupAction()`에서도 모든 인스턴스의 고아 `.sessions/` 폴더를 정리한다.
- `launcher/ui/dialogs/MultiLaunchDialog.h`, `launcher/ui/dialogs/MultiLaunchDialog.cpp`
  - 계정 체크 리스트(`Select All` / `Clear`), 계정당 복사본 수(1~16), `Normal`/`Offline` 모드, 오프라인 닉네임, 실행 간격(ms), 총 실행 세션 요약 라벨을 제공하는 대화상자를 구현했다.
- `launcher/ui/pages/instance/LogPage.h`, `launcher/ui/pages/instance/LogPage.cpp`, `launcher/ui/pages/instance/LogPage.ui`
  - 상단 `sessionBar`에 `QTabBar` 기반 세션 탭(`#<index> - <account> [Running/Exited/Stopped]`)과 `Kill Session` 버튼을 추가했다. 종료된 탭은 닫기 버튼으로 정리할 수 있다.
- `launcher/ui/MainWindow.cpp`, `launcher/ui/InstanceWindow.h`, `launcher/ui/InstanceWindow.cpp`, `launcher/ui/instanceview/InstanceDelegate.cpp`
  - 실행 중에도 런치 버튼/액션이 비활성화되지 않으며, 2개 이상 실행 시 Kill 버튼이 개별 세션 종료 또는 일괄 종료 메뉴를 띄운다(메뉴가 열린 사이 세션이 정리되는 레이스에 대비해 `QPointer<LaunchTask>` 적용).
  - 인스턴스 카드 우측 상단 실행 배지에 2개 이상 실행 시 파란색 세션 수 배지를 함께 렌더링한다.
