# Mortal Launcher

Mortal Launcher is a fork of Prism Launcher (`11.1.1`) designed to launch multiple Minecraft clients simultaneously from a single instance directory, using either multiple copies of the same account or multiple accounts at once, while keeping mods, resource packs, shaders, and worlds shared.

This project is an independent fork and is not endorsed by or affiliated with the Prism Launcher project (`https://prismlauncher.org`).

## Key Features

- Single-instance multi-session launch: run multiple concurrent sessions from one instance without duplicating heavy modpacks.
- Shared assets, isolated per-session configs:
  - Primary active session uses the instance root directly.
  - Concurrent overlay sessions under `<instanceRoot>/.sessions/<sessionId>/` share `mods`, `coremods`, `nilmods`, `resourcepacks`, `texturepacks`, `shaderpacks`, `datapacks`, `resources`, `screenshots`, and `saves` via Windows NTFS directory junctions (`DeviceIoControl` / `FSCTL_SET_REPARSE_POINT`, no UAC elevation required; copy fallback on non-NTFS).
  - Each overlay session gets its own copy of `options.txt`, `optionsof.txt`, `optionsshaders.txt`, `servers.dat`, `config/`, and `defaultconfigs/` (excluding `*.lock`), plus isolated `bin/`, `natives/`, and `logs/`, and deletes temporary session folders automatically on exit.
- Multi-account launch UI:
  - `Launch with Account` quick submenu and `Multi-Account Launch...` dialog (select accounts, copies per account, Normal/Offline mode, stagger interval).
  - Running session count badge on instance cards, per-session tabs with `Kill Session` in the console log view, and individual or `Kill All` actions.
- Isolated launcher identity: uses `mortallauncher.exe` and `%APPDATA%\MortalLauncher` so existing `%APPDATA%\PrismLauncher` data is untouched.

## Architecture & Tech Stack

- Language & Standard: C++20, Java (`NewLaunch.jar` / `JavaCheck.jar`)
- Framework: Qt 6 (`6.10.2` - Core, Widgets, Network, NetworkAuth, Concurrent, Xml, OpenGL, Test)
- Build System & Package Manager: CMake (`windows_msvc` preset with Ninja Multi-Config), MSVC (`cl.exe`), vcpkg, KDE Extra CMake Modules (`ECM`)
- Core Libraries & APIs:
  - `libarchive`, `zlib`, `liblzma`, `zstd`, `lz4`, `bzip2` (archive/compression)
  - `cmark`, `tomlplusplus`, `libqrencode`, `libnbtplusplus`
  - Win32 File/Reparse Point API (`CreateFileW`, `DeviceIoControl` with `FSCTL_SET_REPARSE_POINT`) for UAC-free NTFS junctions

## Build (Windows / MSVC)

```powershell
$env:VCPKG_ROOT = "C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg"
cmake --preset windows_msvc -DCMAKE_C_COMPILER=cl.exe -DCMAKE_CXX_COMPILER=cl.exe -DCMAKE_PREFIX_PATH=C:/Qt/6.10.2/msvc2022_64 -DLauncher_APP_BINARY_NAME=mortallauncher
cmake --build --preset windows_msvc --config Debug
```

## Packaging (Setup, Optional Portable, UPX, GPG)

Output files are placed in `dist/` using `scripts/package.ps1` (NSIS 3.13, optional UPX 5.x, optional GnuPG):

```powershell
# Default Setup installer only (dist/MortalLauncher-Setup.exe + SHA256SUMS.txt)
.\scripts\package.ps1

# Setup + Portable ZIP + UPX packing (main exe only) + GPG detached signatures (.asc)
.\scripts\package.ps1 -EnablePortable -EnableUpx -EnableGpgSign

# Equivalent CMake package target flags
cmake --preset windows_msvc -DLauncher_PACKAGE_PORTABLE=ON -DLauncher_PACKAGE_UPX=ON -DLauncher_PACKAGE_GPG=ON
cmake --build build --config Release --target package_bundle
```

## Security & Configuration Notes

- Never commit `.env` files, tokens, or local account files (`accounts.json`); `.env` and `secrets/` are ignored in `.gitignore`.
- Before public redistribution, replace or clear `Launcher_MSA_CLIENT_ID` and `Launcher_CURSEFORGE_API_KEY` in `CMakeLists.txt` with your own registered keys in accordance with upstream redistribution terms.
