# Phase 1 완료: Qt 6 설치, 브랜딩 분리 및 베이스 빌드 검증

## 1. 수행한 작업
1. Qt 6.10.2 설치
   - `aqtinstall` (`3.1.21`)을 이용해 `C:\Qt\6.10.2\msvc2022_64` 경로에 `qtbase`, `qtimageformats`, `qtnetworkauth`, `qtsvg`, `qttools` 등을 설치했다.
2. CMake / MSVC / vcpkg 환경 구성 및 트러블슈팅
   - 초기 CMake 실행 시 시스템 `PATH`의 LLVM Clang(GNU 모드)이 자동 선택되어 `MSVC` 전용 분기와 어긋나는 현상을 확인했다.
   - `vcvars64.bat` 초기화 후 `-DCMAKE_C_COMPILER=cl.exe -DCMAKE_CXX_COMPILER=cl.exe`를 명시하여 MSVC `19.51` (`cl.exe`)로 통일하고 `vcpkg` manifest 의존성 16개를 빌드했다.
3. JDK 25 호환성 수정
   - `libraries/javacheck/CMakeLists.txt`와 `libraries/launcher/CMakeLists.txt`가 `-target 7 -source 7`을 고정 사용하여 JDK 25 (`25.0.5`)에서 컴파일이 실패함을 확인했다.
   - 사용자 확인 후 `Java_VERSION VERSION_GREATER_EQUAL "20"`일 때 `-target 8 -source 8`을 사용하도록 조건 분기를 추가했다.
4. `MortalLauncher` 브랜딩 및 데이터 경로 분리
   - 기존 `%APPDATA%\PrismLauncher` 사용자 데이터를 보호하기 위해 `CMakeLists.txt`에서 `Launcher_APP_BINARY_NAME`을 `mortallauncher`로 변경하고, `program_info/CMakeLists.txt`에서 `Launcher_CommonName`을 `MortalLauncher`, `Launcher_DisplayName`을 `Mortal Launcher`, `Launcher_AppID`를 `org.mortallauncher.MortalLauncher`로 분리했다.
   - `launcher/main.cpp`의 `Q_INIT_RESOURCE(prismlauncher)`를 `Q_INIT_RESOURCE(mortallauncher)`로 수정하여 리소스 심볼 링크 오류(`LNK2001`)를 해결했다.
5. 베이스 빌드 및 단위 테스트 실행 (`ctest`)
   - `build\Debug\mortallauncher.exe` 빌드 및 링크에 성공했다.
   - `ctest --preset windows_msvc --build-config Debug` 결과 21개 중 20개 테스트가 통과했다 (`GZip`, `GradleSpecifier`, `MojangVersionFormat`, `Library`, `ResourceFolderModel`, `ResourcePackParse`, `TexturePackParse`, `DataPackParse`, `ShaderPackParse`, `WorldSaveParse`, `ParseUtils`, `Task`, `INIFile`, `JavaVersion`, `Packwiz`, `Index`, `Version`, `MetaComponentParse`, `CatPack`, `XmlLogs`).
   - 유일하게 실패한 `FileSystem` 테스트(`Exit code 0xc0000409`)는 `tests/FileSystem_test.cpp` 내 `test_link()`가 Windows 비관리자 환경에서 심볼릭 링크 생성 실패 후 `mortallauncher_filelink.exe` UAC 권한 상승(`runas`)을 호출하면서 비대화형 환경에서 타임아웃 발생한 것이 원인임을 코드로 확인했다.

## 2. 판단 근거 및 시사점
- `FileSystem_test.cpp`의 실패 자체가 Windows 일반 사용자 환경에서 심볼릭 링크가 UAC를 유발함을 재확인해 주었다. 따라서 Mortal Launcher의 세션 오버레이에서는 UAC 없이 생성 가능한 **Windows NTFS 디렉터리 정션(Junction)** 을 사용하는 설계가 필수적이다.
- JDK 20 이상 조건 분기는 CI(JDK 17) 호환성을 유지하면서 최신 JDK 로컬 환경에서도 추가 JDK 설치 없이 빌드할 수 있게 한다.
