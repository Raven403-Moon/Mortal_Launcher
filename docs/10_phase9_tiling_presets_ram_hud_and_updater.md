# Phase 9: Auto-Tiling, Presets, RAM Budget Guard, HUD Metrics, Log Window Tear-Off, Security Audit, and GitHub Updater

## Summary of Changes

1. **Multi-Launch Options, Presets, and Auto-Join Server**
   - Added `launcher/launch/MultiLaunchOptions.h` and `launcher/launch/MultiLaunchOptions.cpp`:
     - Unified `MultiLaunchOptions` struct encapsulating accounts, copies per account, launch mode, interval, validated server target (`MinecraftTarget`), window size override, per-session heap cap (`maxMemOverrideMiB`), save isolation (`isolateSaves`), desktop auto-tiling (`autoTileWindows`), and safe crash auto-restart (`autoRestartOnCrash`).
     - Added per-instance preset persistence (`multilaunch_presets.json`) via `MultiLaunchPreset::loadPresets` / `savePresets` / `sanitizePresetName`.
     - Added `MultiLaunchOptions::recommendedSafeSessionRamMiB` and `computeRamBudgetWarning` using `HardwareInfo::totalRamMiB()` / `availableRamMiB()`.
   - Updated `MultiLaunchDialog` (`launcher/ui/dialogs/MultiLaunchDialog.h/.cpp`) with:
     - Top Preset bar (`Preset`, `Save`, `Delete`) to load/save/remove named launch configurations.
     - Server address input with validation (`parseServerTarget`), per-session `Auto-cap RAM` checkbox/spinbox, live estimated memory warning label, `Isolate saves`, `Auto-tile windows`, and `Auto-restart crashed sessions` toggles.
   - Updated `MainWindow` right-click instance context menu (`launcher/ui/MainWindow.cpp`) with a `Launch Preset` submenu for one-click preset execution.

2. **Win32 Game Window Auto-Tiling, Focus Switcher, and Live Process Telemetry**
   - Added `launcher/ui/WindowTiler.h` and `launcher/ui/WindowTiler.cpp`:
     - `computeGridRects`: balanced non-overlapping grid computation using native Win32 work area (`SystemParametersInfoW(SPI_GETWORKAREA)`).
     - `tileWindowsForPids` and `focusWindowForPid`: Win32 `EnumWindows` / `SetWindowPos` / `SetForegroundWindow` restricted strictly to tracked child PIDs.
     - `queryProcessMemoryBytes`: reads working set usage with minimal `PROCESS_QUERY_LIMITED_INFORMATION` rights via `K32GetProcessMemoryInfo`.
   - Updated `Application` (`launcher/Application.h/.cpp`), `LaunchController` (`launcher/LaunchController.h/.cpp`), `LaunchTask` (`launcher/launch/LaunchTask.h/.cpp`), `MinecraftInstance` (`launcher/minecraft/MinecraftInstance.h/.cpp`), `LauncherPartLaunch` (`launcher/minecraft/launch/LauncherPartLaunch.cpp`), and `PrepareSessionOverlay` (`launcher/minecraft/launch/PrepareSessionOverlay.h/.cpp`):
     - Propagated `-Xmx` override (`overrideMaxMemMiB`) into `MinecraftInstance::javaArguments`.
     - Added `isolateSaves` support in `PrepareSessionOverlay` so concurrent overlay sessions get isolated empty `saves/` directories instead of junctioning the master world saves.
     - Added batch auto-tile polling in `Application::scheduleAutoTileForInstance` and manual `Tile` triggering (`Application::tileInstanceWindows`).
     - Added bounded crash auto-restart (up to 3 attempts, 1500 ms delay, active only if the JVM process actually started and was not manually killed/aborted).

3. **Split HUD Enhancements and Chrome-Style Single-Window Tear-Off / Re-Merge**
   - Upgraded `LogPage` and `SessionLogPane` (`launcher/ui/pages/instance/LogPage.h/.cpp/.ui`):
     - Upgraded `LogFormatProxyModel` to `QSortFilterProxyModel` to support live keyword filtering across all docked and detached panes (`filterBar` + `filterAllCheckbox`).
     - Added live PID RAM (`MB`) and session uptime (`MM:SS`) labels refreshed by a 1s `QTimer`.
     - Added `Game` focus button, `Ctrl+1..Ctrl+8` shortcuts to focus panes and game windows, and a `Tile` button in the session toolbar.
     - Implemented `DetachedLogWindow` and header drag/click tear-off (`Popout` -> standalone window, and `Dock / Merge to HUD` or closing the detached window to snap the live session pane back into sorted HUD order).

4. **GitHub Updater Configuration (`Raven403-Moon/Mortal_Launcher`) and Repository Cleanup**
   - Configured `CMakeLists.txt` and `program_info/CMakeLists.txt` so `Launcher_UPDATER_GITHUB_REPO` points to `https://github.com/Raven403-Moon/Mortal_Launcher`, `Launcher_BUG_TRACKER_URL` points to `https://github.com/Raven403-Moon/Mortal_Launcher/issues`, and `Launcher_BUILD_ARTIFACT` defaults to `Windows-MSVC` on MSVC (removing the empty `$penv{ARTIFACT_NAME}` override in `CMakePresets.json`).
   - Built and bundled `mortallauncher_updater.exe` into `install/`, `MortalLauncher-Windows-MSVC-Setup.exe`, and `MortalLauncher-Windows-MSVC-Portable.zip` alongside `manifest.txt` in `scripts/package.ps1`.
   - Fixed the `--version` / `--help` Win32 console-less modal dialog hang in `Application.cpp` and `PrismUpdater.cpp` so `mortallauncher_updater.exe` reads `mortallauncher.exe --version` reliably on Windows.
   - Untracked `GEMINI.md` (`git rm --cached GEMINI.md`) and ignored it in `.gitignore`; updated `README.md` with project overview, stack/frameworks/APIs, run instructions, and build steps.

## Security Audit and Hardening Findings

1. **Updater URL Scheme, Host Allowlist, and Filename Sanitization** (`launcher/updater/prismupdater/PrismUpdater.cpp`):
   - Enforced `https` scheme and `github.com` host check plus owner/repo character regex (`^[A-Za-z0-9_.-]+$`) and segment count guard in `loadReleaseList()`.
   - Enforced `https`, GitHub release/CDN host allowlist (`github.com`, `*.githubusercontent.com`), positive asset size, and single-segment filename validation in `downloadAsset()`.
   - Hardened `moveAndFinishUpdate()` against `manifest.txt` path traversal (`..`, drive letters, leading separators, and out-of-target copy check) and validated that the marker target directory exists.
   - Fixed `setBetaAllowed()` settings key mismatch (`"auto_beta"` -> `"allow_beta"`) and rejected malformed `-`/newline version tags in `PrismExternalUpdater.cpp`.
2. **Server Address Flag Injection Guard** (`launcher/launch/MultiLaunchOptions.cpp`):
   - `parseServerTarget()` rejects addresses starting with `-`, whitespace, control characters, quotes, backslashes, and shell metacharacters.
3. **Minimal-Privilege Process Inspection and Batch Cancellation** (`launcher/ui/WindowTiler.cpp`, `launcher/Application.cpp`):
   - `WindowTiler::queryProcessMemoryBytes()` opens child PIDs strictly with `PROCESS_QUERY_LIMITED_INFORMATION` via `K32GetProcessMemoryInfo`.
   - Added `launchBatchGeneration` token tracking in `Application::launchMultiple()` and `kill()` so any queued staggered launches are cancelled immediately when `Kill All` is triggered.
4. **Known Residual Considerations**:
   - Auto-restart defaults to OFF per batch; if enabled on a broken modpack setup that launches the JVM and immediately exits non-zero, it retries up to 3 times with a 1.5s interval before stopping.
   - `Launcher_MSA_CLIENT_ID` and `Launcher_CURSEFORGE_API_KEY` remain upstream defaults and should be replaced or cleared prior to public release redistribution.

## Verification Results

- **Release `ctest` (excluding `FileSystem` symlink test)**: 23/23 passed (`100% tests passed, 0 failed`).
- **Debug `ctest` (excluding `FileSystem` symlink test)**: 23/23 passed (`100% tests passed, 0 failed`).
- **Packaging (`scripts/package.ps1 -EnablePortable -OutputDir dist`)**:
  - `dist/MortalLauncher-Windows-MSVC-Setup.exe`
  - `dist/MortalLauncher-Windows-MSVC-Portable.zip`
  - `dist/MortalLauncher-Portable/` (including `mortallauncher_updater.exe` and `manifest.txt`)
  - `dist/SHA256SUMS.txt`
- **Live PC Desktop E2E Verification (`run_live_e2e_phase9.ps1`)**:
  - Verified `--version`, `mortallauncher_updater.exe` rejection of insecure `--update-url` (`exit=1`), and live GitHub API check against `Raven403-Moon/Mortal_Launcher`.
  - Saved preset `Phase9Grid` to `multilaunch_presets.json`, launched 6 concurrent Swing Java GUI sessions (`MortalSim`) with auto-capped `-Xmx2752m`, validated `mc.test.local:25565` join flags, verified isolated `saves/` on overlay sessions `#2..#6` while sharing `mods/`, observed pixel-aligned 2x3 auto-tiling across all 6 windows, tested live Global Filter bar, tested Chrome-style `Popout` tear-off into `[Detached]` window and `Dock / Merge to HUD` recovery, and verified `log1.log..log6.log` + overlay cleanup (`PHASE9_LIVE_E2E_SUCCESS`).
