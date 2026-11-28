# Phase 11: Optional Build-Time API Keys and Disabled-Mode Guards

## Motivation and Decisions

- **CMake & Packaging Options (Option A)**:
  - Cleared hardcoded upstream defaults for `Launcher_IMGUR_CLIENT_ID`, `Launcher_MSA_CLIENT_ID`, and `Launcher_CURSEFORGE_API_KEY` in `CMakeLists.txt` so they default cleanly to empty strings (`""`) when omitted (with optional `ENV{Launcher_...}` fallback and a non-secret configure status log).
  - Updated `scripts/package.ps1` with optional `-MsaClientId`, `-CurseForgeApiKey`, `-ImgurClientId`, and `-Configure` parameters, applying them through a temporary CMake preload file (`-C ... FORCE`, removed immediately in `finally`) so cached keys do not leak across builds and literal `$` characters inside CurseForge keys are preserved intact.
  - Updated `README.md` build examples and API key policy notes accordingly.
- **Disabled-Mode UI and Runtime Guards**:
  - `launcher/Application.h`, `launcher/Application.cpp`: Added `Application::SupportsImgur`, trimmed whitespace on MSA/CurseForge/Imgur key checks, and emitted `capabilitiesChanged()` when `updateCapabilities()` changes active capability flags.
  - `launcher/ui/pages/global/APIPage.cpp`: Trimmed saved `MSAClientIDOverride`, `FlameKeyOverride`, and `ModrinthToken` values and invoked `APPLICATION->updateCapabilities()` inside `applySettings()` so runtime overrides take effect without restarting.
  - `launcher/ui/pages/global/AccountListPage.cpp`: Connected `capabilitiesChanged()` to toggle `actionAddMicrosoft` visibility and empty-list guidance dynamically, and guarded `on_actionAddMicrosoft_triggered()` against missing MSA configuration.
  - `launcher/ui/pages/instance/ScreenshotsPage.cpp`: Disabled and hid `actionUpload` (toolbar, context menu, selection handler, and click handler) when `SupportsImgur` is disabled.
  - `launcher/ui/MainWindow.cpp`: Guarded `curseforge://` and `mortallauncher://install?platform=curseforge` imports when `SupportsFlame` is disabled.
- **Existing `dist/` Preservation (Option 1)**:
  - Left `dist/MortalLauncher-Windows-MSVC-Setup.exe`, `dist/MortalLauncher-Windows-MSVC-Portable.zip`, `dist/MortalLauncher-Portable/`, and `dist/SHA256SUMS.txt` untouched from commit `386d03d` (with Prism default API keys compiled in as requested by the user).

## Verification

- Verified `scripts/package.ps1 -EnablePortable -OutputDir dist_verify` with omitted API keys configured `Optional API keys: MSA=disabled, CurseForge=disabled, Imgur=disabled` and built cleanly under MSVC (`/WX` warnings as errors).
- Verified `ctest --test-dir build -C Release -E FileSystem --output-on-failure`: 23/23 passed (`100% tests passed, 0 tests failed out of 23`).
- Verified `ctest --test-dir build -C Debug -E FileSystem --output-on-failure`: 23/23 passed (`100% tests passed, 0 tests failed out of 23`). (`FileSystem` test excluded due to pre-existing environment symlink/file permission filter.)
- Verified isolated live GUI launch of disabled-API `dist_verify/MortalLauncher-Portable/mortallauncher.exe -d <temp> --alive --show-window`: remained running (`HasExited=False`), created `live.check`, and displayed `Mortal Launcher Quick Setup - Mortal Launcher 11.1.1-main`.
- Verified `scripts/package.ps1 -SkipBuild -Configure -NoSetup -EnablePortable -MsaClientId "11111111-1111-4111-8111-111111111111" -CurseForgeApiKey '$2a$10$test$key' -ImgurClientId "testimgur" -OutputDir dist_verify` wrote literal `$2a$10$test$key`, `11111111-1111-4111-8111-111111111111`, and `testimgur` into `build/CMakeCache.txt`, then resetting without API flags cleared all three cache entries back to `""`. Removed temporary `dist_verify/`.
- Confirmed `dist/` file timestamps (`2026-11-28 19:57`) and `dist/SHA256SUMS.txt` hashes remained completely unchanged before and after verification.

## Security and Policy Follow-up Items

- Public binary distribution policy: While `CMakeLists.txt` no longer ships third-party keys in source, uploading the preserved `386d03d` `dist/` artifacts (which include Prism default keys) to public GitHub Releases still carries CurseForge/MSA/Imgur terms and rate-limit/revocation risks; replacing them with your own registered keys (and Mojang-approved MSA Client ID via `https://aka.ms/mce-reviewappid`) is recommended before broad public distribution.
- Note that `.github/workflows/build.yml` and `.github/workflows/release.yml` remain upstream-structured and do not yet pass GitHub Actions secrets for `-DLauncher_MSA_CLIENT_ID`, `-DLauncher_CURSEFORGE_API_KEY`, or `-DLauncher_IMGUR_CLIENT_ID`.
- Note on `dist/` vs source parity: Because `dist/` was intentionally preserved at `386d03d`, it does not yet include the Phase 11 runtime capability and Imgur/CurseForge guard fixes unless rebuilt explicitly later.
