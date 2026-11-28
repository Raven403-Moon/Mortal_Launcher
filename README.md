# Mortal Launcher

Mortal Launcher is a Windows desktop Minecraft launcher forked from Prism Launcher (`11.1.1`) and MultiMC, designed to launch multiple concurrent game sessions from a single instance without duplicating heavy modpacks.

**Notice:** This project is an independent modified fork. It is **not** Prism Launcher and is **not** endorsed by or affiliated with the Prism Launcher project (`https://prismlauncher.org`) or MultiMC.

## Key Features

- **Single-instance multi-session overlay**:
  - The first active session uses the instance game directory directly.
  - Concurrent sessions launch under `<instanceRoot>/.sessions/<sessionId>/` and attach `mods`, `coremods`, `nilmods`, `resourcepacks`, `texturepacks`, `shaderpacks`, `datapacks`, `resources`, `screenshots`, and optional `saves` using Windows NTFS directory junctions (no UAC elevation required; copy fallback on non-NTFS).
  - Config files (`options.txt`, `optionsof.txt`, `optionsshaders.txt`, `servers.dat`, `config/`, `defaultconfigs/`) and per-session `bin/`, `natives/`, and `logs/` are isolated and removed cleanly on exit.
  - Optional `Isolate saves` mode omits `saves/` from shared junctions in overlay sessions to prevent singleplayer world lock collisions.
- **Multi-launch presets, RAM guard & auto-tiling**:
  - Account selector, session count slider/spinbox (`1..16`), Normal / Offline / Demo launch modes, auto-numbered player names, window size presets, launch interval, auto-join server (`host[:port]`), and per-instance saved presets (`multilaunch_presets.json`, also runnable from the right-click `Launch Preset` menu).
  - Live RAM budget warnings and `Auto-cap RAM per session` (`-Xmx` override), crash auto-restart (capped at 3 retries), and Win32 screen auto-tiling.
- **Split HUD console & Chrome-style window detach/merge**:
  - Concurrent sessions share a single console window laid out in a tiled terminal HUD (`1..8` panes) with live PID memory (`MB`), uptime (`MM:SS`), `Game` foreground switcher (`Ctrl+1..Ctrl+8`), `Tile` button, live keyword filtering across panes, and numbered session log export (`log1.log`, `log2.log`, ...).
  - Any single pane can be torn off via `Popout` or header drag into a standalone window and merged back into its sorted HUD slot via `Dock / Merge to HUD` or closing the detached window.
- **Isolated identity & self-updater**:
  - Uses `mortallauncher.exe` and `%APPDATA%\MortalLauncher` to avoid touching existing Prism Launcher data, with `mortallauncher_updater.exe` configured for `https://github.com/Raven403-Moon/Mortal_Launcher` releases.

## Tech Stack, Frameworks & APIs

- **Languages**: C++20, Java (`NewLaunch.jar`, `NewLaunchLegacy.jar`, `JavaCheck.jar`)
- **Framework**: Qt 6 (`6.10.2` - Core, Widgets, Gui, Network, NetworkAuth, Concurrent, Xml, OpenGL, Test)
- **Build & Packaging**: CMake (`windows_msvc` preset, Ninja Multi-Config), MSVC (`cl.exe`), vcpkg, KDE Extra CMake Modules (`ECM`), NSIS (`makensis`)
- **Bundled Libraries**: `libarchive`, `zlib`, `liblzma`, `zstd`, `lz4`, `bzip2`, `cmark`, `tomlplusplus`, `libqrencode`, `libnbtplusplus`
- **Windows APIs**:
  - Win32 File / Reparse Point API (`CreateFileW`, `DeviceIoControl` with `FSCTL_SET_REPARSE_POINT`) for UAC-free NTFS junctions
  - Win32 Window & Process Telemetry API (`EnumWindows`, `SetWindowPos`, `SetForegroundWindow`, `SystemParametersInfoW`, `OpenProcess`, `K32GetProcessMemoryInfo`)
  - Win32 Memory Status API (`GlobalMemoryStatusEx`)
- **External APIs**: Mojang / Microsoft Authentication APIs, Prism Meta (`meta.prismlauncher.org`), Modrinth / CurseForge APIs, GitHub Releases API (self-updater)

## How to Run

- **Installed build**: run `MortalLauncher-Windows-MSVC-Setup.exe` and start `Mortal Launcher`.
- **Portable build**: extract `MortalLauncher-Windows-MSVC-Portable.zip` (or use `dist/MortalLauncher-Portable/`) with `portable.txt` next to `mortallauncher.exe` and run `mortallauncher.exe`.
- **Multi-session launch**: right-click an instance -> `Multi-Launch` (or pick a saved preset under `Launch Preset`), choose accounts or copy count, and click `Launch Sessions`.

## Build & Package (Windows / MSVC)

```powershell
$env:VCPKG_ROOT = "C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg"
cmake --preset windows_msvc -DCMAKE_C_COMPILER=cl.exe -DCMAKE_CXX_COMPILER=cl.exe -DCMAKE_PREFIX_PATH=C:/Qt/6.10.2/msvc2022_64 -DLauncher_APP_BINARY_NAME=mortallauncher
cmake --build --preset windows_msvc --config Release
ctest --test-dir build -C Release -E FileSystem --output-on-failure

# Build NSIS Setup + Portable ZIP (external API keys disabled cleanly when omitted)
.\scripts\package.ps1 -EnablePortable

# Optional API keys at build time (MSA / CurseForge / Imgur)
.\scripts\package.ps1 -EnablePortable -MsaClientId "<client-id>" -CurseForgeApiKey '<api-key>' -ImgurClientId "<imgur-id>"

# Optional UPX packing (main exe only) and GPG detached signatures (.asc)
.\scripts\package.ps1 -EnablePortable -EnableUpx -EnableGpgSign
```

## Forking, Redistribution & Prism Launcher Policy Notice

In accordance with Prism Launcher's upstream forking and redistribution policy and [CMakeLists.txt](CMakeLists.txt) guidelines:

1. **Non-Affiliation**: Mortal Launcher is a modified fork, is **not** Prism Launcher, and is **not** endorsed by or affiliated with the Prism Launcher project (`https://prismlauncher.org`).
2. **API Keys Policy**:
   - Upstream API keys (`Launcher_MSA_CLIENT_ID`, `Launcher_CURSEFORGE_API_KEY`, and `Launcher_IMGUR_CLIENT_ID`) default to empty strings (`""`) in [CMakeLists.txt](CMakeLists.txt). Omitting them builds with Microsoft authentication, CurseForge integration, and Imgur screenshot uploads cleanly disabled.
   - Supply your own registered credentials at build time via `-DLauncher_...` / `scripts/package.ps1` flags (or configure Microsoft/CurseForge keys at runtime under `Settings -> APIs`), and never copy third-party Prism-exclusive keys into public derivative releases.
   - Building or distributing binaries with third-party keys constitutes acceptance of the respective terms:
     - Microsoft Identity Platform Terms of Use (`https://docs.microsoft.com/en-us/legal/microsoft-identity-platform/terms-of-use`)
     - CurseForge 3rd Party API Terms and Conditions (`https://support.curseforge.com/en/support/solutions/articles/9000207405-curse-forge-3rd-party-api-terms-and-conditions`)
3. **Distribution Platform Slug**: If packaging for a specific distribution or platform repository, set `Launcher_BUILD_PLATFORM` cleanly to identify that distribution.
4. **Secrets Exclusion**: Never commit `.env` files, personal tokens, `accounts.json`, or local workspace instruction files (`GEMINI.md`).

## License

- All launcher source code is licensed under **GPL-3.0-only** ([LICENSE](LICENSE)).
- Upstream Prism Launcher / MultiMC icon assets and third-party license notices are documented in [COPYING.md](COPYING.md); inherited Prism/MultiMC graphic assets remain under **CC BY-SA 4.0**.
