# Builds the portable MSS Player folder: exe + Qt runtime + libmpv + FFmpeg.
# Usage:
#   powershell -ExecutionPolicy Bypass -File packaging\windows\package-portable.ps1 `
#       -BuildDir build -Config Release -MpvDir deps\mpv -OutDir dist\portable [-Zip]
param(
    [string]$BuildDir = "build",
    [string]$Config = "Release",
    [string]$MpvDir = "deps\mpv",
    [string]$OutDir = "dist\portable",
    [string]$FfmpegDir = "",
    [switch]$Zip
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent (Split-Path -Parent $PSScriptRoot)
if (-not (Test-Path $root)) { $root = (Get-Location).Path }

function Find-Exe([string]$name) {
    $candidates = @(
        (Join-Path $BuildDir "$Config\$name.exe"),
        (Join-Path $BuildDir "$name.exe")
    )
    foreach ($candidate in $candidates) { if (Test-Path $candidate) { return (Resolve-Path $candidate).Path } }
    throw "Could not find $name.exe under $BuildDir. Build first: cmake --build build --config $Config"
}

$exe = Find-Exe "mss-player"
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
Copy-Item $exe (Join-Path $OutDir "mss-player.exe") -Force

# libmpv runtime
$mpvDll = Get-ChildItem -Path $MpvDir -Include "mpv-2.dll", "libmpv-2.dll" -File -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $mpvDll) { throw "libmpv runtime DLL (mpv-2.dll / libmpv-2.dll) not found in $MpvDir. Download the libmpv dev build first." }
Copy-Item $mpvDll.FullName (Join-Path $OutDir $mpvDll.Name) -Force
Write-Host "libmpv runtime: $($mpvDll.Name)"

# FFmpeg helpers (optional but needed for probing and thumbnails)
if ($FfmpegDir -and (Test-Path $FfmpegDir)) {
    foreach ($tool in @("ffmpeg.exe", "ffprobe.exe")) {
        $found = Get-ChildItem -Path $FfmpegDir -Filter $tool -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
        if ($found) { Copy-Item $found.FullName (Join-Path $OutDir $tool) -Force }
    }
}

# Qt runtime (windeployqt)
$windeployqt = Get-Command windeployqt -ErrorAction SilentlyContinue
if ($windeployqt) {
    & $windeployqt.Source --release --no-translations --no-system-d3d-compiler --no-opengl-sw (Join-Path $OutDir "mss-player.exe")
} else {
    Write-Warning "windeployqt not on PATH. Qt DLLs must be copied manually."
}

# Portable marker + docs
New-Item -ItemType File -Force -Path (Join-Path $OutDir "portable.txt") | Out-Null
Copy-Item "README.md" (Join-Path $OutDir "README.md") -Force -ErrorAction SilentlyContinue
Copy-Item "docs\BUILD_WINDOWS.md" (Join-Path $OutDir "BUILD_WINDOWS.md") -Force -ErrorAction SilentlyContinue

if ($Zip) {
    $version = "2.1.0"
    if (Test-Path "CMakeLists.txt") {
        $line = Select-String -Path "CMakeLists.txt" -Pattern "VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)" | Select-Object -First 1
        if ($line) { $version = $line.Matches[0].Groups[1].Value }
    }
    $zipPath = Join-Path (Split-Path -Parent $OutDir) "MSS-Player-$version-portable.zip"
    if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
    Compress-Archive -Path (Join-Path $OutDir "*") -DestinationPath $zipPath
    Write-Host "Portable archive: $zipPath"
}

Write-Host "Portable folder ready: $OutDir"
