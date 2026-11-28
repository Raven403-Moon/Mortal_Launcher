# Phase 10: Prism Launcher Policy Compliance and mortallauncher:// Protocol Isolation

## Motivation and Actions Taken

1. **README.md Policy Alignment** (`README.md`)
   - Added explicit non-affiliation and non-endorsement notice stating Mortal Launcher is an independent modified fork and is not Prism Launcher (`https://prismlauncher.org`) or MultiMC.
   - Separated source code license (`GPL-3.0-only`, `LICENSE`) and inherited graphic assets license (`CC BY-SA 4.0`, `COPYING.md`).
   - Documented upstream API key handling guidelines in `CMakeLists.txt` (`Launcher_MSA_CLIENT_ID`, `Launcher_CURSEFORGE_API_KEY`, `Launcher_IMGUR_CLIENT_ID`) along with Microsoft Identity Platform and CurseForge third-party terms notices.

2. **Exclusive `mortallauncher://` URL Protocol Registration**
   - `program_info/win_install.nsi.in`: Removed `HKCU\Software\Classes\prismlauncher` registration so Mortal Launcher installer no longer overwrites an existing Prism Launcher installation's deep-link handler. Kept `mortallauncher://` (`@Launcher_APP_BINARY_NAME@`) and `curseforge://` handlers, and added uninstall cleanup for `HKCU\Software\Classes\mortallauncher`.
   - `program_info/org.prismlauncher.PrismLauncher.desktop.in`: Removed `x-scheme-handler/prismlauncher;` so only `x-scheme-handler/mortallauncher;` and `x-scheme-handler/curseforge;` remain registered.
   - `launcher/ui/MainWindow.cpp`: Restricted external modpack import URL scheme handling in `processURLs` from `prismlauncher` / `@Launcher_APP_BINARY_NAME@` to `BuildConfig.LAUNCHER_APP_BINARY_NAME` (`mortallauncher://`).
   - `launcher/minecraft/auth/steps/MSAStep.cpp`: Already binds Windows OAuth scheme callback to `mortallauncher://oauth/microsoft` via `BuildConfig.LAUNCHER_APP_BINARY_NAME`.

## Verification

- Confirmed `build/program_info/win_install.nsi` registers `HKCU\Software\Classes\mortallauncher` and `HKCU\Software\Classes\curseforge` pointing to `"$INSTDIR\mortallauncher.exe" "%1"`, deletes `HKCU\Software\Classes\mortallauncher` on uninstall, and yields 0 matches for `prismlauncher`.
- Rebuilt both Release and Debug targets via MSVC/Ninja with exit code 0.
- Ran `ctest --test-dir build -C Release -E FileSystem --output-on-failure`: 23/23 passed (`100% tests passed, 0 tests failed out of 23`, 5.09 sec).
- Ran `ctest --test-dir build -C Debug -E FileSystem --output-on-failure`: 23/23 passed (`100% tests passed, 0 tests failed out of 23`). (`FileSystem` test excluded due to pre-existing environment symlink/file permission filter.)
- Repackaged artifacts via `scripts/package.ps1 -SkipBuild -EnablePortable -OutputDir dist`:
  - `dist/MortalLauncher-Windows-MSVC-Setup.exe` (SHA256 `c1b433f38317d869d4f4e5b4ad9c06e30c3a7669da3c0eedfdfe8ebac79e05d5`)
  - `dist/MortalLauncher-Windows-MSVC-Portable.zip` (SHA256 `dd0d8c4602fa384a65a5539fcbff1c4a85ed01b94571d84f620788b4533cbad3`)
- Ran isolated GUI smoke launch against `dist/MortalLauncher-Portable/mortallauncher.exe` in a temporary portable directory (`-d <temp> --alive --show-window`): process remained alive (`HasExited=False`), created `live.check`, opened window `Mortal Launcher Quick Setup - Mortal Launcher 11.1.1-main`, and initialized `mortallauncher.cfg`.

## Security and Policy Follow-up Items

- `CMakeLists.txt` still contains upstream default values for `Launcher_MSA_CLIENT_ID`, `Launcher_CURSEFORGE_API_KEY`, and `Launcher_IMGUR_CLIENT_ID` so local development builds keep working out of the box. Before publishing public releases or installers, clear or replace these defaults in `CMakeLists.txt` or inject your own keys at build time using CMake CLI flags / `.gitignore`-excluded `CMakeUserPresets.json`.
- Note on uninstall: `win_install.nsi.in` keeps `HKCU\Software\Classes\curseforge` during uninstall (since another launcher may also handle `curseforge://` or it was inherited), whereas `HKCU\Software\Classes\mortallauncher` is cleanly removed.
- `AboutDialog` / `credits.html` and optional UI refinements (`SplitLogHud` search bar, instance right-click launch preset menu) remain optional non-blocking follow-ups.
