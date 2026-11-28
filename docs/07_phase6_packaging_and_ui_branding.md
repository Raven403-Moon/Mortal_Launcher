# Phase 6 패키징 파이프라인(Setup / Portable / UPX / GPG) 및 UI·아이콘·배경 개편 기록

## 1. 작업 내용 및 설계 의도

### 1.1 빌드 및 패키징 자동화 (`Setup`, 선택형 `Portable`, `UPX`, `GPG`)
- **도구 설치 및 NSIS 보강**
  - 비관리자 권한 사용자 영역(`%LOCALAPPDATA%\Programs\NSIS\makensis.exe`)에 공식 `NSIS 3.13` 포터블 바이너리를 설치했다.
  - [program_info/win_install.nsi.in](file:///c:/Users/Moon/Desktop/Mortal_Launcher/program_info/win_install.nsi.in)에서 `SETUP_OUT_FILE`, `SETUP_ICON_FILE` 매크로 오버라이드를 지원하고, 업데이터 비활성 빌드 시 오류를 막기 위해 `mortallauncher_updater.exe`에 `/nonfatal`을 추가했다.
- **통합 패키징 스크립트 및 CMake 타깃**
  - [scripts/package.ps1](file:///c:/Users/Moon/Desktop/Mortal_Launcher/scripts/package.ps1)을 추가했다.
    - 기본 실행: Release 빌드 -> `install\` 배포 -> NSIS `dist\MortalLauncher-Setup.exe` + `dist\SHA256SUMS.txt` 생성.
    - `-EnablePortable`: `program_info/portable.txt`가 포함된 `dist\MortalLauncher-Portable\` 및 `dist\MortalLauncher-Portable.zip` 추가 생성.
    - `-EnableUpx`: 설치된 `upx 5.3.0`으로 메인 `mortallauncher.exe`만 `--best --lzma` 압축(UAC 매니페스트가 있는 `mortallauncher_filelink.exe`, DLL 및 Setup 인스톨러 본체는 안정성을 위해 제외).
    - `-EnableGpgSign` (기본 키 `-GpgKeyId 09617B5442C8AB6D`): 생성된 패키지 및 `SHA256SUMS.txt`에 대해 `.asc` 분리 서명(`gpg --armor --detach-sign`) 생성 후 `gpg --verify`로 검증.
  - [CMakeLists.txt](file:///c:/Users/Moon/Desktop/Mortal_Launcher/CMakeLists.txt)에 `Launcher_PACKAGE_SETUP`, `Launcher_PACKAGE_PORTABLE`, `Launcher_PACKAGE_UPX`, `Launcher_PACKAGE_GPG`, `Launcher_GPG_KEY_ID` 옵션과 `package_bundle` 타깃을 추가해 CMake 워크플로우에서도 동일 옵션을 제어할 수 있게 했다.
  - [.gitignore](file:///c:/Users/Moon/Desktop/Mortal_Launcher/.gitignore)에 `/dist/`, `MortalLauncher-Setup.exe`, `MortalLauncher-Portable.zip`을 추가하고 [README.md](file:///c:/Users/Moon/Desktop/Mortal_Launcher/README.md)에 패키징 명령어를 정리했다.

### 1.2 아이콘, 배경 및 UI 테마 리뉴얼 (네이비 다크 + 시안 블루)
- **기하학 메탈릭 아이콘 제작**:
  - 딥 네이비 격자 팔각 프레임과 티타늄 실버/시안 블루 입체 `M` 모노그램을 적용한 [org.mortallauncher.MortalLauncher.svg](file:///c:/Users/Moon/Desktop/Mortal_Launcher/program_info/org.mortallauncher.MortalLauncher.svg), [org.mortallauncher.MortalLauncher_256.png](file:///c:/Users/Moon/Desktop/Mortal_Launcher/program_info/org.mortallauncher.MortalLauncher_256.png), 멀티해상도(16~256px) [mortallauncher.ico](file:///c:/Users/Moon/Desktop/Mortal_Launcher/program_info/mortallauncher.ico)를 생성하고 [program_info/CMakeLists.txt](file:///c:/Users/Moon/Desktop/Mortal_Launcher/program_info/CMakeLists.txt)가 Prism 아이콘 대신 이를 참조하도록 변경했다.
  - [Application.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/Application.cpp)에 `setWindowIcon(logo())`를 추가해 Setup 마법사 포함 모든 창에 새 아이콘이 반영되도록 했으며, 첫 실행 기본 테마를 `dark`로 지정했다.
- **네이비 다크 + 시안 블루 UI 및 테크 그리드 배경**:
  - [DarkTheme.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/themes/DarkTheme.cpp): 딥 네이비 팔레트(`#0F172A`, `#0A101E`)와 시안 블루 하이라이트(`#0EA5E9`, `#38BDF8`), 툴바/버튼/탭바/상태바 QSS 미세 스타일을 적용했다.
  - [InstanceView.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/instanceview/InstanceView.cpp): 기본 배경에 네이비 그라데이션, 36px 테크 그리드, 144px 십자 교차 마커, 우측 하단 `M` 모노그램 및 `MORTAL LAUNCHER` 워터마크를 `QPainter` 벡터로 렌더링했다(다크/라이트 테마 팔레트 자동 적응, `TheCat` 토글과 호환).
  - [InstanceDelegate.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/instanceview/InstanceDelegate.cpp), [VisualGroup.cpp](file:///c:/Users/Moon/Desktop/Mortal_Launcher/launcher/ui/instanceview/VisualGroup.cpp): 둥근 카드 선택 프레임(radius 6px), 시안 블루 선택 테두리 및 세션 카운트 배지, 그룹 구분선 시안 색조를 적용했다.

## 2. 검증 결과

1. **기본 옵션(`.\scripts\package.ps1 -SkipBuild`)**: `MortalLauncher-Setup.exe`, `SHA256SUMS.txt`만 생성되고 포터블/UPX/GPG 산출물은 생성되지 않음을 확인했다.
2. **전체 옵션(`-SkipBuild -EnablePortable -EnableUpx`)**:
   - `upx --best --lzma`가 `mortallauncher.exe`를 `9,577,472 bytes -> 4,370,432 bytes` (`45.63%`)로 압축.
   - `dist\MortalLauncher-Setup.exe` (`19,572,081 bytes`), `dist\MortalLauncher-Portable.zip` (`19,277,219 bytes`), `dist\MortalLauncher-Portable\`, `dist\SHA256SUMS.txt` (`190 bytes`) 생성 확인.
3. **GPG 서명(`-EnableGpgSign`) 검증**:
   - 로컬 키 `09617B5442C8AB6D`(`Raven`)는 암호(passphrase)가 설정되어 있어 비대화형 백그라운드 셸에서는 `gpg: signing failed: Timeout`으로 중단되었다(대화형 터미널에서 실행 시 암호 입력 창을 통해 서명 가능).
   - 격리된 임시 `GNUPGHOME` 테스트 키(`F7704DD9280320A6AF27FC6D2510322600236F4F`)로 `-EnableGpgSign` 실행 시 `.asc` 분리 서명 2건 생성 및 `gpg --verify` (`Good signature`) 통과를 확인했다.
4. **Release 단위 테스트**:
   - `FileSystem.exe` 비-UAC 25개 테스트(`test_junction_and_overlay_cleanup` 포함): `25 passed, 0 failed, 0 skipped`.
   - `ctest --preset windows_msvc --build-config Release -E "^FileSystem$"` (`MultiSession` 포함): `21/21` (`100% passed, 0 failed`, `4.41 sec`).
5. **UPX 패킹 실행 파일 실제 GUI 검증**:
   - 외부 Qt/vcpkg PATH를 제거한 상태에서 `dist\MortalLauncher-Portable\mortallauncher.exe` 실행, Setup 창 -> `Mortal Launcher 11.1.1-main` 메인 창 전환(`816x639`) 및 새 아이콘·네이비 다크 UI·테크 그리드/모노그램 배경 스크린샷을 육안 확인했다.

## 3. 보안 및 개선 필요 사항 점검

1. **GPG 서명 실행 안내**: 현재 `dist\`에는 사용자 키 암호 대기 타임아웃 때문에 `.asc` 파일이 생성되어 있지 않다. 실제 배포 서명 시 사용자 터미널에서 `.\scripts\package.ps1 -SkipBuild -EnablePortable -EnableUpx -EnableGpgSign`을 실행해 암호를 입력하면 `.asc` 서명이 완성된다.
2. **UPX 오탐 및 Authenticode 미서명**: UPX 패킹은 일부 백신에서 오탐을 유발할 수 있고, Windows Authenticode 코드 서명이 없으므로 타 PC 실행 시 SmartScreen 경고가 발생할 수 있다.
3. **NSIS URL 핸들러 및 뉴스 피드**: `win_install.nsi.in`이 `prismlauncher://` URL 스킴도 등록하므로 기존 Prism Launcher와 동일 PC에서 `.mrpack`/URL 연결이 경합할 수 있으며, 하단 뉴스 바(`NEWS_RSS_URL`)는 아직 업스트림 Prism Launcher RSS를 가리킨다.
4. **타 PC 배포 시 MSVC 런타임**: `NScurl` 플러그인 미포함 및 `NO_COMPILER_RUNTIME` 설정으로 인해 타인의 PC에는 Visual C++ 2015-2022 Redistributable (x64)가 필요하다.
