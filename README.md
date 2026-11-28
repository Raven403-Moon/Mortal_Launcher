# Mortal Launcher

Mortal Launcher is a Windows desktop Minecraft launcher forked from Prism Launcher (`11.1.1`) and focused on launching multiple concurrent game sessions from a single instance without duplicating heavy modpacks.

This project is an independent fork and is not endorsed by or affiliated with Prism Launcher (`https://prismlauncher.org`).

## Key Features

- Multi-session overlay launch:
  - Primary session uses the instance game directory directly.
  - Concurrent sessions run under `<instanceRoot>/.sessions/<sessionId>/` and attach `mods`, `coremods`, `nilmods`, `resourcepacks`, `texturepacks`, `shaderpacks`, `datapacks`, `resources`, `screenshots`, and optional `saves` via Windows NTFS directory junctions (no UAC elevation required; copy fallback on non-NTFS).
  - Configs (`options.txt`, `optionsof.txt`, `optionsshaders.txt`, `servers.dat`, `config/`, `defaultconfigs/`) and per-session `bin/`, `natives/`, and `logs/` are isolated and cleaned up on exit.
  - Optional `Isolate saves` toggle skips junctioning `saves/` for overlay sessions to prevent singleplayer world lock collisions.
- Multi-launch workflow & safeguards:
  - Slider/spin count selector (1 to 16), Normal / Offline / Demo launch modes, auto-numbered player names, window size presets, launch stagger interval, auto-join server (`host[:port]`), and saved per-instance presets (`multilaunch_presets.json`, also accessible directly from the instance right-click `Launch Preset` menu).
  - Live RAM budget check and `Auto-cap RAM per session` (`-Xmx` override), safe crash auto-restart (capped at 3 retries), and Win32 screen auto-tiling for active game windows.
- Split HUD console & Chrome-style log tear-off:
  - Multiple sessions appear inside one console window in a tiled terminal HUD (`1..8` panes) with live PID RAM (`MB`) and uptime (`MM:SS`), `Game` foreground switcher (`Ctrl+1..Ctrl+8`), `Tile` button, live keyword filtering across panes, and numbered log exports (`log1.log`, `log2.log`, ...).
  - Any single log pane can be torn off via `Popout` or header drag into an independent window and docked back cleanly into the split grid via `Dock / Merge to HUD` or closing the torn-off window.
- Isolated launcher identity & self-updater:
  - Runs as `mortallauncher.exe` with `%APPDATA%\MortalLauncher` data separation and `mortallauncher_updater.exe` configured against `https://github.com/Raven403-Moon/Mortal_Launcher` releases.

## Tech Stack, Frameworks & APIs

- Languages: C++20, Java (`NewLaunch.jar` / `JavaCheck.jar`)
- UI & Application Framework: Qt 6 (`6.10.2` - Core, Widgets, Gui, Network, NetworkAuth, Concurrent, Xml, OpenGL, Test)
- Build & Tooling: CMake (`windows_msvc` preset, Ninja Multi-Config), MSVC (`cl.exe`), vcpkg, KDE Extra CMake Modules (`ECM`), NSIS (`makensis`)
- Libraries: `libarchive`, `zlib`, `liblzma`, `zstd`, `lz4`, `bzip2`, `cmark`, `tomlplusplus`, `libqrencode`, `libnbtplusplus`
- Windows System APIs:
  - Win32 File / Reparse Point API (`CreateFileW`, `DeviceIoControl` with `FSCTL_SET_REPARSE_POINT`) for UAC-free NTFS junctions
  - Win32 Window & Process Telemetry API (`EnumWindows`, `SetWindowPos`, `SetForegroundWindow`, `SystemParametersInfoW`, `OpenProcess`, `K32GetProcessMemoryInfo`)
  - Win32 Global Memory API (`GlobalMemoryStatusEx`) for RAM budgeting
- External Services: Mojang / Microsoft MSA OAuth, Prism Meta (`meta.prismlauncher.org`), Modrinth / CurseForge APIs, GitHub Releases API (updater)

## How to Run

- Installed version: run `MortalLauncher-Windows-MSVC-Setup.exe` and launch `Mortal Launcher` from the Start Menu or install directory.
- Portable version: extract `MortalLauncher-Windows-MSVC-Portable.zip` (or copy `dist/MortalLauncher-Portable/`) and run `mortallauncher.exe` (keep `portable.txt` beside the executable for self-contained data storage).
- Multi-session usage: right-click any instance -> `Multi-Launch` (or pick a saved preset under `Launch Preset`), choose accounts or Demo/Offline copy count, and click `Launch Sessions`.

## Build & Package (Windows / MSVC)

```powershell
$env:VCPKG_ROOT = "C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg"
cmake --preset windows_msvc -DCMAKE_C_COMPILER=cl.exe -DCMAKE_CXX_COMPILER=cl.exe -DCMAKE_PREFIX_PATH=C:/Qt/6.10.2/msvc2022_64 -DLauncher_APP_BINARY_NAME=mortallauncher
cmake --build --preset windows_msvc --config Release
ctest --test-dir build -C Release -E FileSystem --output-on-failure

# Setup installer + Portable ZIP (dist/MortalLauncher-Windows-MSVC-Setup.exe, dist/MortalLauncher-Windows-MSVC-Portable.zip)
.\scripts\package.ps1 -EnablePortable

# Optional UPX packing (main exe only) and GPG detached signatures (.asc)
.\scripts\package.ps1 -EnablePortable -EnableUpx -EnableGpgSign
```

## Security & Privacy Notes

- Never commit `.env` files, API tokens, `accounts.json`, or local rule files (`GEMINI.md`); `.env` and `GEMINI.md` are excluded in `.gitignore`.
- Before public redistribution, replace or clear `Launcher_MSA_CLIENT_ID` and `Launcher_CURSEFORGE_API_KEY` in `CMakeLists.txt` with your own registered credentials.
