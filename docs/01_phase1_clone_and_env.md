# Phase 1: 저장소 클론 및 빌드 환경 조사

## 1. 수행한 작업
1. 로컬 Windows 환경 점검
   - Git (`C:\Program Files\Git\cmd\git.exe`), Visual Studio 18 Community (MSVC `14.51.36231`, `cmake.exe`, `ninja.exe`, `vcpkg.exe`), Python 3.12, Java가 설치되어 있음을 확인했다.
   - Qt 6 및 MSYS2는 미설치 상태임을 확인했다.
2. 사용자 설계 및 환경 결정 확정
   - 기준 저장소: 공식 `PrismLauncher/PrismLauncher` `11.1.1` 안정 태그 기준 포크 구성
   - Qt 6 준비 방식: Python `aqtinstall`을 통해 `C:\Qt` 경로에 Qt 6 (MSVC 64비트) 설치
   - 설정 동기화 정책: 실행 시 원본 인스턴스에서 복사 후 세션별 독립 유지 (계정별 창 크기, 음소거 등 분리)
   - 중복 실행 및 정리 정책: 같은 계정 중복 실행 시 별도 경고 없이 즉시 실행, 세션 종료 시 임시 세션 폴더 자동 삭제
3. 저장소 클론
   - `GEMINI.md`가 이미 존재하는 `c:\Users\Moon\Desktop\Mortal_Launcher` 루트를 유지하기 위해 `git init` 후 `upstream` 원격 저장소(`https://github.com/PrismLauncher/PrismLauncher.git`)의 `11.1.1` 태그를 fetch하고 `main` 브랜치를 생성했다.
   - 서브모듈(`libraries/libnbtplusplus`)을 재귀적으로 초기화했다.
4. 빌드 설정 및 CI 워크플로우 분석
   - `CMakeLists.txt`에서 C++20, Qt 6.4 이상(`Core`, `CoreTools`, `Widgets`, `Concurrent`, `Network`, `Test`, `Xml`, `NetworkAuth`, `OpenGL`) 및 `cmark`, `libqrencode`, `LibArchive`, `tomlplusplus`, `ZLIB`, `ECM` 의존성을 확인했다.
   - `.github/workflows/build.yml` 및 `.github/actions/setup-dependencies`에서 Windows MSVC CI 기준이 Qt `6.10.2` (`qtimageformats`, `qtnetworkauth` 모듈 포함) + `windows_msvc` 프리셋(`Ninja Multi-Config` + `vcpkg`)임을 확인했다.

## 2. 판단 근거 및 주의사항
- `Mortal_Launcher` 루트에 이미 `GEMINI.md`가 있어 일반 `git clone .`은 실패하므로, 빈 저장소 초기화 후 `upstream` 태그를 체크아웃하는 방식을 택했다.
- Prism Launcher CI가 검증한 동일 Qt 버전(`6.10.2`)과 프리셋(`windows_msvc`)을 따라야 빌드 실패 가능성을 최소화할 수 있다.
- 포크 이후 배포 전 `CMakeLists.txt` 내 `Launcher_MSA_CLIENT_ID`, `Launcher_CURSEFORGE_API_KEY`, `Launcher_UPDATER_GITHUB_REPO` 등 Prism Launcher 고유 키/URL은 별도 분리 여부를 점검해야 한다.
