# Phase 2 설계: 다중 세션 실행 코어 및 세션 오버레이 아키텍처

## 1. 실제 코드 조사로 파악한 핵심 제약 지점

Prism Launcher `11.1.1` 소스 코드를 직접 분석한 결과, 다중 실행을 위해 수정이 필요한 핵심 지점은 다음과 같다.

1. `launcher/BaseInstance.h`, `launcher/BaseInstance.cpp`
   - `m_isRunning` (`bool`)과 `m_launchProcess` (`std::unique_ptr<LaunchTask>`)가 1:1 단일 실행 구조다.
   - `canLaunch()`가 `!hasVersionBroken() && !isRunning()`을 반환하여 실행 중 재실행을 막는다.
   - `setMinecraftRunning(bool)`이 `m_timeStarted` 단일 타임스탬프로 플레이타임을 계산하므로, 두 창이 동시에 켜지면 시간 집계가 덮어써지거나 중복 계산된다.
2. `launcher/Application.h`, `launcher/Application.cpp`
   - `m_instanceExtras[instance->id()]`가 단일 `std::unique_ptr<LaunchController> controller`만 보관한다.
   - `Application::launch()`가 `canLaunch()` 실패 후 `isRunning()` 분기에서 콘솔 창만 포커스한다.
   - `Application::kill()`과 `Application::controllerFinished()`도 단일 컨트롤러만 처리한다.
3. `launcher/minecraft/MinecraftInstance.cpp` 및 `LaunchStep` 클래스들
   - `MinecraftInstance::createLaunchTask()`가 `gameRoot()`, `binRoot()`, `getNativePath()`를 인스턴스 공유 경로로 사용한다.
   - `ExtractNatives::finalize()`가 `instanceRoot()/natives/`를 `removeRecursively()`로 삭제하므로, 두 번째 세션이 종료될 때 실행 중인 첫 번째 세션의 DLL 폴더를 지워버릴 수 있다.
   - `ModMinecraftJar`가 `binRoot()/minecraft.jar`를 공유한다.
4. `launcher/FileSystem.cpp`
   - `FS::create_link`는 `std::filesystem::create_directory_symlink`를 사용하므로 Windows 일반 권한에서 UAC가 필요하다.
   - `FS::deletePath()`는 `fs::remove_all()`을 호출한다. 정션이 포함된 임시 세션 폴더 정리 시 정션 대상 원본 폴더가 영향을 받지 않도록 명시적인 정션 안전 해제 로직(`FILE_ATTRIBUTE_REPARSE_POINT` 검사 후 `RemoveDirectoryW`)과 단위 테스트 검증이 필요하다.
5. `launcher/minecraft/auth/ClaimAccount.cpp`, `MinecraftAccount.cpp`
   - `ClaimAccount`는 `UseLock`으로 `Usable::m_useCount`를 증감시키며, `MinecraftAccount::shouldRefresh()`는 `isInUse()`가 참이면 토큰 갱신을 건너뛴다. 따라서 동일 계정으로 여러 세션을 실행해도 기존 세션의 토큰이 무효화되지 않고 안전하게 공존한다.
6. `launcher/ui/MainWindow.cpp`, `InstanceWindow.cpp`, `LogPage.cpp`, `InstanceDelegate.cpp`
   - `MainWindow::on_actionLaunchInstance_triggered()`가 `!m_selectedInstance->isRunning()`을 하드코딩으로 검사한다.
   - `LogPage`는 단일 `LaunchTask*`와 단일 `LogModel`만 바인딩한다.
   - `InstanceDelegate::drawBadges()`는 실행 중 여부만 아이콘으로 표시하고 동시 실행 세션 수는 표시하지 않는다.

## 2. 다중 세션 코어 설계

### 2.1 세션 모델 (`LaunchTask` + `BaseInstance`)
- 각 `LaunchTask`는 고유 `sessionId`, 표시 라벨(`#1 - 계정명`), 계정 표시명, 오버레이 여부(`isOverlaySession`), 유효 게임 디렉터리(`effectiveGameRoot`), 유효 네이티브 디렉터리(`effectiveNativePath`)를 보관한다.
- `BaseInstance`는 단일 `m_launchProcess` 대신 세션 목록(`m_launchTasks`)과 활성 세션 수(`runningSessionCount()`)를 관리한다.
- `BaseInstance::canLaunch()`는 `!hasVersionBroken()`만 검사하여 실행 중에도 새 세션을 열 수 있게 한다.
- `BaseInstance::isRunning()`은 `runningSessionCount() > 0`일 때 참을 반환한다. 이를 통해 실행 중 인스턴스 삭제(`MainWindow::on_actionDeleteInstance_triggered`), 폴더 이름 변경(`InstanceDirUpdate.cpp`), 버전 컴포넌트 편집(`PackProfile.cpp`) 보호 장치는 그대로 유지된다.
- `BaseInstance::setMinecraftRunning(bool)`은 `m_runningMinecraftCount` 카운터를 두어 첫 게임 진입(`0 -> 1`) 시 시작 시각을 기록하고 마지막 게임 종료(`1 -> 0`) 시 플레이타임을 저장한다.

### 2.2 `Application` 다중 컨트롤러 관리
- `InstanceXtras`의 `std::unique_ptr<LaunchController> controller`를 `std::vector<std::unique_ptr<LaunchController>> controllers`로 확장한다.
- `Application::launch()`는 호출 시마다 새 `LaunchController`와 고유 세션 ID를 생성해 실행한다.
- `Application::launchMultiple()`을 추가하여 여러 계정 또는 동일 계정 N개 실행 요청을 짧은 간격(기본 800ms) 큐로 순차 실행해 인증/디스크 병목을 완화한다.
- `Application::kill(instance)`는 전체 세션을 한 번의 확인 창으로 종료하며, `Application::killSession(instance, launchTask)`로 특정 세션만 개별 종료할 수 있게 한다.
- `Application::controllerFinished()`는 종료된 특정 컨트롤러만 목록에서 제거하고, 모든 컨트롤러가 끝났을 때만 `AutoCloseConsole` 조건을 적용한다.

## 3. 세션 디렉터리 격리(Session Overlay) 및 NTFS 정션 설계

### 3.1 Primary 세션과 Overlay 세션 구분
- **Primary 세션**: 인스턴스의 기본 `gameRoot()`(`.minecraft` 또는 `minecraft`)를 점유 중인 활성 세션이 없을 때 실행되는 첫 세션은 기본 `gameRoot()`와 기본 `natives/`를 그대로 사용한다. 덕분에 일반적인 단일 실행 시 월드 저장(`saves/`), 스크린샷, 설정 변경이 기존과 동일하게 영구 보존된다.
- **Overlay 세션**: 이미 다른 세션이 기본 `gameRoot()`를 사용 중일 때 추가로 실행되는 모든 세션은 `<instanceRoot>/.sessions/<sessionId>/`를 생성해 `--gameDir`로 사용하고, 네이티브 폴더도 `<instanceRoot>/.sessions/<sessionId>_natives/`로 분리한다.

### 3.2 Overlay 폴더 구성 규칙 (`PrepareSessionOverlay` LaunchStep)
- **NTFS 디렉터리 정션(Junction) 연결** (존재하는 경우에만, non-NTFS 드라이브에서는 복사 폴백):
  - `mods`, `coremods`, `nilmods`, `resourcepacks`, `texturepacks`, `shaderpacks`, `datapacks`, `resources`, `screenshots`, `saves`
- **세션 시작 시 독립 복사** (Windows 파일 잠금 방지 및 세션별 독립 설정 유지):
  - `options.txt`, `optionsof.txt`, `optionsshaders.txt`, `servers.dat`
  - `config/`, `defaultconfigs/` (`.lock` 파일 제외 복사)
- **세션별 신규 생성 및 자동 정리**:
  - `logs/`, `crash-reports/`, `bin/`, `.fabric/`, `.mixin.out/`, `server-resource-packs/`
- **종료 및 앱 시작 시 안전 정리**:
  - `FS::removeSessionOverlay(path)`는 먼저 디렉터리 내 모든 항목(하위 포함)의 `FILE_ATTRIBUTE_REPARSE_POINT` 여부를 검사해 정션/심볼릭 링크를 `RemoveDirectoryW`로 안전하게 끊은 뒤, 남은 일반 파일과 디렉터리만 삭제한다.
  - 비정상 종료로 잔존한 `<instanceRoot>/.sessions/*` 폴더는 다음 런처 시작 시 또는 인스턴스 실행 시 정리할 수 있도록 안전장치를 둔다(활성 세션이 없는 경우).

## 4. UI / UX 설계 (표준 Qt Widgets 패턴 준수)
1. **실행 메뉴 확장 (`MinecraftInstance::populateLaunchMenu`)**
   - `&Launch` (기존과 동일하게 기본/인스턴스 계정으로 새 세션 실행)
   - `Launch with &Account` 서브메뉴 (등록된 계정 목록, 스킨 아이콘 및 `[In Use]` 표시, 클릭 시 해당 계정으로 즉시 새 세션 실행)
   - `&Multi-Account Launch...` (다중 실행 다이얼로그 실행)
   - 기존 `Launch &Offline`, `Launch &Demo`, `Profilers` 유지
2. **`MultiLaunchDialog` 신규 구현**
   - 계정 체크박스 리스트(전체 선택/해제) + 선택된 계정당 실행 수(`1..10`) 스핀박스 + 실행 모드(Normal/Offline) + 순차 실행 간격(`ms`) 설정
   - 동일 계정 N개 실행과 여러 계정 동시 실행을 단일 화면에서 처리
3. **인스턴스 목록 배지 및 상태 표시 (`InstanceDelegate`, `MinecraftInstance::getStatusbarDescription`)**
   - 2개 이상 세션이 실행 중일 때 `status-running` 배지 위에 실행 중인 세션 수(`2`, `3` 등) 표시
   - 상태바 설명에 활성 세션 수 표기
4. **콘솔 창 세션 탭 (`InstanceWindow`, `LogPage`)**
   - `LogPage` 상단에 `QTabBar`를 추가해 세션별 탭(`#1 - 계정A [실행 중]`, `#2 - 계정B [실행 중]`, 종료된 세션은 `[종료]`/`[오류]`)으로 실시간 로그 분리 확인
   - 완료된 세션 탭은 닫기(`x`) 버튼으로 정리 가능
   - `InstanceWindow`와 `MainWindow`의 `Kill` 동작은 실행 중 세션이 1개면 즉시 확인 후 종료하고, 2개 이상이면 개별 세션 종료 및 전체 종료를 고를 수 있는 메뉴를 표시
