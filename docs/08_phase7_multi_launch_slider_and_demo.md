# Phase 7 우클릭 멀티 실행 슬라이더 및 데모/오프라인 다중 실행 개선 기록

## 1. 작업 내용 및 설계 의도

1. **우클릭 메뉴 및 우측 툴바 직통 진입 ([MainWindow.ui](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/MainWindow.ui), [MainWindow.h](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/MainWindow.h), [MainWindow.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/MainWindow.cpp))**
   - 기존에는 `Launch` 버튼 옆 작은 하위 메뉴를 열어야만 `Multi-Account Launch...`가 보였으나, `fileMenu`(인스턴스 우클릭 메뉴 원본)와 `instanceToolBar`의 `Launch` 바로 아래에 `Multi-Launch...` 액션(`actionMultiLaunchInstance`)을 추가해 우클릭 즉시 한 번에 접근할 수 있게 했다.
2. **마우스 드래그 슬라이더(`1 ~ 16`) 및 모드 확장 ([MultiLaunchDialog.h](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/dialogs/MultiLaunchDialog.h), [MultiLaunchDialog.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/dialogs/MultiLaunchDialog.cpp))**
   - 마우스로 드래그해 한 번에 띄울 개수를 조절할 수 있는 `1 ~ 16` 범위의 가로 `QSlider`(`copiesSlider`)를 추가하고 옆의 `QSpinBox`(`copiesSpin`)와 양방향 동기화했다.
   - `Launch mode`에 `Demo (No Account Required)`를 추가하고, 등록된 계정이 없을 때는 자동으로 `Demo` 모드가 기본 선택되어 계정 없이도 슬라이더로 즉시 여러 창을 띄울 수 있게 했다.
   - `Auto-number multiple copies (Player_1, Player_2...)` 체크박스를 추가(기본값 ON)하고, 체크한 계정 수(0~1개 vs 2개 이상)와 모드(`Normal`/`Offline`/`Demo`)에 따라 라벨(`Launch count:` / `Copies per account:`) 및 요약 문구가 실시간으로 바뀌도록 구성했다.
   - 헤드리스/위젯 단위 테스트에서 안전하게 생성할 수 있도록 `APPLICATION_DYN` null 가드를 적용했다.
3. **자동 번호 부여 및 데모/오프라인 다중 팝업 방지 ([Application.h](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/Application.h), [Application.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/Application.cpp), [LaunchController.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/LaunchController.cpp), [MinecraftInstance.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/minecraft/MinecraftInstance.cpp))**
   - `Application::launchMultiple()`에 `autoNumberOfflineNames` 파라미터를 추가했다. `Offline`, `Demo`, 또는 `AccountType::Offline` 계정을 여러 개 동시 실행할 때 동일 기본 닉네임이 2개 이상이면 `_1`, `_2`... 접미사를 Minecraft 닉네임 최대 길이(16자)에 맞춰 자동 부여하고, 각기 다른 닉네임이 1개씩만 실행될 때는 원래 이름을 유지한다.
   - `LaunchController::decideAccount()`에서 `m_wantedLaunchMode == LaunchMode::Demo`일 때 불필요한 "계정 없음" 경고 및 계정 선택 창을 건너뛰게 했고, `LaunchController::login()`에서 `Demo` 모드 및 `Offline` 계정에 전달된 `m_offlineName`을 우선 사용해 N개 창 실행 시 매번 닉네임 입력 창이 뜨지 않도록 개선했다(정품 소유 확인 `ownsMinecraft` 검증은 우회하지 않음).
4. **단위 테스트 추가 ([MultiLaunchDialog_test.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/tests/MultiLaunchDialog_test.cpp), [tests/CMakeLists.txt](file:///c:/Users/Moon/Desktop/Mortal_Launcher/tests/CMakeLists.txt))**
   - 슬라이더/스핀박스 범위(`1..16`) 및 양방향 동기화, 기본 `Demo` 선택, `Offline`/`Normal` 전환 시 위젯 활성화 상태, 자동 번호 체크박스 토글을 검증하는 `MultiLaunchDialogTest`를 추가했다.

## 2. 빌드 및 테스트 검증 결과

1. **Debug 빌드 및 테스트**:
   - `MultiLaunchDialog.exe`: `3 passed, 0 failed, 0 skipped`
   - `FileSystem.exe` (비-UAC 25개 항목): `25 passed, 0 failed, 0 skipped`
   - `ctest --preset windows_msvc --build-config Debug -E "^FileSystem$"`: `22/22` (`100% passed, 0 failed`, `6.10 sec`)
2. **Release 빌드, 패키징 및 테스트**:
   - `scripts\package.ps1 -BuildType Release -EnablePortable -EnableUpx` 완료:
     - `dist\MortalLauncher-Setup.exe` (`19,656,297 bytes`)
     - `dist\MortalLauncher-Portable.zip` (`19,361,723 bytes`), `dist\MortalLauncher-Portable\`
     - `dist\SHA256SUMS.txt` (`190 bytes`)
   - `Release` 테스트: `MultiLaunchDialog`, `MultiSession`, `FileSystem` 비-UAC 포함 전체 `ctest` `22/22` (`100% passed, 0 failed`, `4.15 sec`) 통과.
   - UPX 패킹된 `dist\MortalLauncher-Portable\mortallauncher.exe` 단독 기동(`REL_UPX_LIVE_ALIVE=True`, `Mortal Launcher 빠른 설치 - Mortal Launcher 11.1.1-main`) 확인.

## 3. 보안 및 개선 필요 사항 점검

1. **오프라인 모드 정품 계정 조건**: `Offline` 모드는 Prism Launcher 기본 정책상 최소 1개의 Minecraft 소유 MSA 계정이 등록되어 있어야 데모로 전환되지 않고 오프라인 실행된다. 계정이 전혀 없는 상태에서는 `Demo` 모드를 사용하면 슬라이더로 원하는 개수만큼 즉시 띄울 수 있다.
2. **16자 닉네임 절단 경계**: `autoNumberOfflineNames` 활성화 시 닉네임이 14~16자인 경우 `_1`, `_10` 접미사를 붙이기 위해 끝부분을 자르므로, 앞 13~14자가 동일한 긴 닉네임 여러 개를 동시에 쓰면 이름이 겹칠 수 있다.
3. **GPG 서명 별도 실행**: 개인 GPG 키(`09617B5442C8AB6D`)는 암호 입력이 필요해 비대화형 빌드에서 제외되었으므로, 서명이 필요할 때 `.\scripts\package.ps1 -SkipBuild -EnablePortable -EnableUpx -EnableGpgSign`을 대화형 PowerShell에서 실행해야 한다.
