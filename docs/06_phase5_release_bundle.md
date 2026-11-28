# Phase 5 Release 빌드 및 독립 실행 번들 배포 기록

## 1. 작업 내용 및 의도
- `Debug` 빌드(`build\Debug\mortallauncher.exe`)는 개발용으로 Qt DLL 경로 지정이 필요하며 용량이 크고 속도가 느리므로, 탐색기에서 더블클릭만으로 바로 실행할 수 있도록 `Release` 빌드와 CMake 공식 배포(`cmake --install`)를 수행했다.
- `CMakePresets.json`의 `ENABLE_LTO=ON` 설정을 유지한 채 `cmake --build --preset windows_msvc --config Release`로 LTCG 최적화 빌드를 생성하고, `cmake --install build --config Release`를 통해 `install\` 폴더에 독립 실행 번들을 구성했다.
- `build\`와 `install\` 폴더는 `.gitignore`에 포함되어 있어 기존 커밋(`4a4d51e`)의 소스 상태를 오염시키지 않는다.

## 2. 배포 산출물 및 검증 결과
- 생성 위치: `c:\Users\Moon\Desktop\Mortal_Launcher\install\mortallauncher.exe` (9,571,840 bytes)
- 함께 배포된 런타임 구성:
  - 보조 실행 파일: `mortallauncher_filelink.exe`
  - 런처 Java 브리지: `jars/JavaCheck.jar`, `jars/NewLaunch.jar`, `jars/NewLaunchLegacy.jar`
  - Qt `6.10.2` Release DLL 및 플러그인(`iconengines/`, `imageformats/`, `platforms/qwindows.dll`, `styles/qmodernwindowsstyle.dll`, `tls/`)
  - vcpkg Release 의존 DLL(`archive.dll`, `bz2.dll`, `cmark.dll`, `liblzma.dll`, `lz4.dll`, `lzo2.dll`, `qrencode.dll`, `tomlplusplus-3.dll`, `zlib1.dll`, `zstd.dll`), `qt.conf`, `qtlogging.ini`
- 검증 결과:
  - 외부 Qt 및 vcpkg PATH를 제거한 셸에서 `install\mortallauncher.exe --dir <scratch/release_smoke> --alive` 실행 시 단독 기동(`Mortal Launcher 빠른 설치 - Mortal Launcher 11.1.1-main`), `live.check` 및 로그 파일 생성을 확인했다.
  - `build\Release\FileSystem.exe` 비(non)-UAC 25개 항목(`test_junction_and_overlay_cleanup` 포함): `25 passed, 0 failed, 0 skipped`.
  - `ctest --preset windows_msvc --build-config Release -E "^FileSystem$"`: `MultiSession` 포함 `21/21` (`100% passed, 0 failed`).

## 3. 보안 및 배포 시 확인 사항
- `launcher/CMakeLists.txt`의 `NO_COMPILER_RUNTIME` 옵션으로 인해 MSVC CRT DLL(`vcruntime140.dll`, `msvcp140.dll`)은 `install\`에 포함되지 않는다. 현재 개발 PC에서는 바로 실행되지만, 다른 PC에 복사해 배포할 때는 Microsoft Visual C++ 2015-2022 Redistributable (x64) 설치가 필요하다.
- 로컬 Release 빌드는 코드 서명이 없으므로 다른 PC에서 실행 시 Windows SmartScreen 경고가 표시될 수 있다.
- 다른 PC나 폴더로 통째로 옮길 때는 `mortallauncher.exe` 단품만 복사하지 말고 `install\` 폴더 전체를 함께 옮겨야 하며, 포터블 모드로 쓰고 싶으면 `install\` 폴더 안에 빈 `portable.txt` 파일을 만들거나 `UserData` 폴더를 두면 된다.
