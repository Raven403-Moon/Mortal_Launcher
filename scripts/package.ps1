param(
    [ValidateSet("Release", "Debug")]
    [string]$BuildType = "Release",
    [switch]$SkipBuild,
    [switch]$Configure,
    [string]$MsaClientId = "",
    [string]$CurseForgeApiKey = "",
    [string]$ImgurClientId = "",
    [switch]$EnableSetup = $true,
    [switch]$NoSetup,
    [switch]$EnablePortable,
    [switch]$EnableUpx,
    [switch]$EnableGpgSign,
    [string]$GpgKeyId = "09617B5442C8AB6D",
    [string]$OutputDir = "dist"
)

$ErrorActionPreference = "Stop"

if (-not $PSBoundParameters.ContainsKey("MsaClientId") -and -not [string]::IsNullOrEmpty($env:Launcher_MSA_CLIENT_ID)) {
    $MsaClientId = $env:Launcher_MSA_CLIENT_ID
}
if (-not $PSBoundParameters.ContainsKey("CurseForgeApiKey") -and -not [string]::IsNullOrEmpty($env:Launcher_CURSEFORGE_API_KEY)) {
    $CurseForgeApiKey = $env:Launcher_CURSEFORGE_API_KEY
}
if (-not $PSBoundParameters.ContainsKey("ImgurClientId") -and -not [string]::IsNullOrEmpty($env:Launcher_IMGUR_CLIENT_ID)) {
    $ImgurClientId = $env:Launcher_IMGUR_CLIENT_ID
}

function Format-CMakeString([string]$Value) {
    if ($null -eq $Value) { return "" }
    return $Value.Replace('\', '\\').Replace('"', '\"').Replace('$', '\$')
}

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
$buildDir = Join-Path $repoRoot "build"
$installDir = Join-Path $repoRoot "install"
$outPath = if ([System.IO.Path]::IsPathRooted($OutputDir)) { $OutputDir } else { Join-Path $repoRoot $OutputDir }
$stageDir = Join-Path $outPath "_stage"
$doSetup = ([bool]$EnableSetup) -and (-not [bool]$NoSetup)

if (-not $doSetup -and -not $EnablePortable.IsPresent) {
    throw "At least one package output (-EnableSetup or -EnablePortable) must be enabled."
}

function Find-Tool([string]$Name, [string[]]$Candidates) {
    $cmd = Get-Command $Name -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    foreach ($candidate in $Candidates) {
        if ($candidate -and (Test-Path $candidate)) { return $candidate }
    }
    $wingetPkgDir = Join-Path $env:LOCALAPPDATA "Microsoft\WinGet\Packages"
    if (Test-Path $wingetPkgDir) {
        $found = Get-ChildItem -Path $wingetPkgDir -Filter ($Name + ".exe") -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($found) { return $found.FullName }
    }
    return $null
}

$cmakeExe = Find-Tool "cmake" @(
    "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
    "C:\Program Files\CMake\bin\cmake.exe"
)
if (-not $cmakeExe) { throw "cmake.exe not found." }

# Ensure tool paths for MSVC/Ninja/Qt when running builds
$ninjaDir = "C:\Program Files\Microsoft Visual Studio\18\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\Ninja"
$cmakeBinDir = Split-Path $cmakeExe -Parent
$qtBinDir = "C:\Qt\6.10.2\msvc2022_64\bin"
$env:VCPKG_ROOT = "C:\Program Files\Microsoft Visual Studio\18\Community\VC\vcpkg"
$env:PATH = "$ninjaDir;$cmakeBinDir;$qtBinDir;$env:PATH"

Push-Location $repoRoot
try {
    if ((-not $SkipBuild) -or $Configure) {
        $vcvars = "C:\Program Files\Microsoft Visual Studio\18\Community\VC\Auxiliary\Build\vcvars64.bat"
        if (-not (Test-Path $vcvars)) { throw "vcvars64.bat not found at $vcvars" }

        $preloadFile = Join-Path $env:TEMP ("mortal_api_preload_" + [guid]::NewGuid().ToString("N") + ".cmake")
        try {
            $preloadLines = @(
                ('set(Launcher_MSA_CLIENT_ID "{0}" CACHE STRING "" FORCE)' -f (Format-CMakeString $MsaClientId)),
                ('set(Launcher_CURSEFORGE_API_KEY "{0}" CACHE STRING "" FORCE)' -f (Format-CMakeString $CurseForgeApiKey)),
                ('set(Launcher_IMGUR_CLIENT_ID "{0}" CACHE STRING "" FORCE)' -f (Format-CMakeString $ImgurClientId))
            )
            Set-Content -Path $preloadFile -Value $preloadLines -Encoding UTF8

            Write-Host "[0/5] Configuring CMake preset windows_msvc (MSA=$(if ($MsaClientId) {'enabled'} else {'disabled'}), CurseForge=$(if ($CurseForgeApiKey) {'enabled'} else {'disabled'}), Imgur=$(if ($ImgurClientId) {'enabled'} else {'disabled'}))..."
            $cfgCmd = "call `"$vcvars`" && cmake -C `"$preloadFile`" --preset windows_msvc -DCMAKE_C_COMPILER=cl.exe -DCMAKE_CXX_COMPILER=cl.exe -DCMAKE_PREFIX_PATH=C:/Qt/6.10.2/msvc2022_64 -DLauncher_APP_BINARY_NAME=mortallauncher -DLauncher_UPDATER_GITHUB_REPO=https://github.com/Raven403-Moon/Mortal_Launcher -DLauncher_BUILD_ARTIFACT=Windows-MSVC -DLauncher_BUG_TRACKER_URL=https://github.com/Raven403-Moon/Mortal_Launcher/issues"
            if (-not $SkipBuild) {
                Write-Host "[1/5] Building Mortal Launcher ($BuildType)..."
                $cfgCmd += " && cmake --build --preset windows_msvc --config $BuildType"
            }
            cmd.exe /c $cfgCmd
            if ($LASTEXITCODE -ne 0) { throw "Configure/Build failed with exit code $LASTEXITCODE" }
        } finally {
            if (Test-Path $preloadFile) {
                Remove-Item -Force $preloadFile -ErrorAction SilentlyContinue
            }
        }
    } else {
        Write-Host "[1/5] Skipping compile (--SkipBuild specified)."
    }

    Write-Host "[2/5] Installing runtime bundle to $installDir..."
    if (Test-Path $installDir) {
        Remove-Item -Recurse -Force $installDir
    }
    & $cmakeExe --install $buildDir --config $BuildType
    if ($LASTEXITCODE -ne 0) { throw "cmake --install failed with exit code $LASTEXITCODE" }

    if (Test-Path $outPath) {
        Remove-Item -Recurse -Force $outPath
    }
    New-Item -ItemType Directory -Force -Path $stageDir | Out-Null
    Copy-Item -Path (Join-Path $installDir "*") -Destination $stageDir -Recurse -Force

    # Optional UPX packing of main executable only (preserve UAC filelink manifest and DLL stability)
    if ($EnableUpx) {
        $upxExe = Find-Tool "upx" @()
        if (-not $upxExe) { throw "UPX requested (-EnableUpx), but upx.exe was not found." }
        $targetExe = Join-Path $stageDir "mortallauncher.exe"
        if (-not (Test-Path $targetExe)) { throw "Missing $targetExe" }
        $beforeSize = (Get-Item $targetExe).Length
        Write-Host "[3/5] Packing mortallauncher.exe with UPX ($upxExe)..."
        & $upxExe --best --lzma $targetExe
        if ($LASTEXITCODE -ne 0) { throw "UPX failed with exit code $LASTEXITCODE" }
        $afterSize = (Get-Item $targetExe).Length
        Write-Host "UPX packed mortallauncher.exe: $beforeSize bytes -> $afterSize bytes"
    } else {
        Write-Host "[3/5] UPX packing disabled (pass -EnableUpx to enable)."
    }

    $deliverables = New-Object System.Collections.Generic.List[string]

    # Write manifest.txt so the portable updater knows which runtime files belong to Mortal Launcher
    $manifestEntries = @(Get-ChildItem -Path $stageDir -Force | Where-Object { $_.Name -ne "portable.txt" } | ForEach-Object { $_.Name })
    $manifestEntries += "manifest.txt"
    Set-Content -Path (Join-Path $stageDir "manifest.txt") -Value $manifestEntries -Encoding UTF8

    # Package Setup installer (default ON)
    if ($doSetup) {
        $makensisExe = Find-Tool "makensis" @(
            (Join-Path $env:LOCALAPPDATA "Programs\NSIS\makensis.exe"),
            "C:\Program Files (x86)\NSIS\makensis.exe",
            "C:\Program Files\NSIS\makensis.exe"
        )
        if (-not $makensisExe) { throw "NSIS makensis.exe not found." }

        $nsiScript = Join-Path $buildDir "program_info\win_install.nsi"
        $setupOut = Join-Path $outPath "MortalLauncher-Windows-MSVC-Setup.exe"
        $iconFile = Join-Path $repoRoot "program_info\mortallauncher.ico"
        if (-not (Test-Path $nsiScript)) { throw "NSIS script not found at $nsiScript" }

        Write-Host "[4/5] Building Setup installer: $setupOut..."
        Push-Location $stageDir
        try {
            & $makensisExe -NOCD "/DSETUP_OUT_FILE=$setupOut" "/DSETUP_ICON_FILE=$iconFile" $nsiScript
            if ($LASTEXITCODE -ne 0) { throw "makensis failed with exit code $LASTEXITCODE" }
        } finally {
            Pop-Location
        }
        $deliverables.Add($setupOut)
    }

    # Optional Portable package (folder + ZIP with portable.txt)
    if ($EnablePortable) {
        $portableDir = Join-Path $outPath "MortalLauncher-Portable"
        $portableZip = Join-Path $outPath "MortalLauncher-Windows-MSVC-Portable.zip"
        Write-Host "[4/5] Creating Portable bundle: $portableZip..."
        New-Item -ItemType Directory -Force -Path $portableDir | Out-Null
        Copy-Item -Path (Join-Path $stageDir "*") -Destination $portableDir -Recurse -Force
        Copy-Item -Path (Join-Path $repoRoot "program_info\portable.txt") -Destination (Join-Path $portableDir "portable.txt") -Force
        Compress-Archive -Path (Join-Path $portableDir "*") -DestinationPath $portableZip -CompressionLevel Optimal -Force
        $deliverables.Add($portableZip)
    }

    Remove-Item -Recurse -Force $stageDir

    # Checksums for all generated packages
    $shaFile = Join-Path $outPath "SHA256SUMS.txt"
    $hashLines = foreach ($file in $deliverables) {
        $h = Get-FileHash -Path $file -Algorithm SHA256
        "{0} *{1}" -f $h.Hash.ToLowerInvariant(), (Split-Path $file -Leaf)
    }
    Set-Content -Path $shaFile -Value $hashLines -Encoding UTF8
    $deliverables.Add($shaFile)

    # Optional GPG detached signatures (.asc)
    if ($EnableGpgSign) {
        $gpgExe = Find-Tool "gpg" @(
            "C:\Program Files\GnuPG\bin\gpg.exe",
            "C:\Program Files (x86)\GnuPG\bin\gpg.exe"
        )
        if (-not $gpgExe) { throw "GPG requested (-EnableGpgSign), but gpg.exe was not found." }
        if ([string]::IsNullOrWhiteSpace($GpgKeyId)) { throw "GPG key ID must not be empty." }

        Write-Host "[5/5] Signing deliverables with GPG key $GpgKeyId..."
        foreach ($file in $deliverables) {
            $ascPath = "$file.asc"
            & $gpgExe --yes --armor --detach-sign -u $GpgKeyId -o $ascPath $file
            if ($LASTEXITCODE -ne 0) {
                throw "gpg detached-sign failed for $file (if your key has a passphrase, run in an interactive desktop session to answer pinentry)."
            }
            & $gpgExe --verify $ascPath $file
            if ($LASTEXITCODE -ne 0) { throw "gpg verify failed for $ascPath" }
        }
    } else {
        Write-Host "[5/5] GPG signing disabled (pass -EnableGpgSign to enable)."
    }

    Write-Host "Packaging completed in: $outPath"
    Get-ChildItem $outPath | Select-Object Name, Length | Format-Table -AutoSize
} finally {
    Pop-Location
}
