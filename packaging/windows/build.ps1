# One-command Windows build for MSS Player.
# Usage (from the repository root, "Developer PowerShell for VS 2022"):
#   powershell -ExecutionPolicy Bypass -File packaging\windows\build.ps1 `
#       -QtDir C:\Qt\6.8.0\msvc2022_64 -MpvDir C:\deps\mpv -FfmpegDir C:\deps\ffmpeg
param(
    [string]$QtDir = "",
    [string]$MpvDir = "",
    [string]$FfmpegDir = "",
    [string]$BuildDir = "build",
    [string]$Config = "Release",
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"

if (-not $QtDir) { $QtDir = $env:QT_ROOT }
if (-not $MpvDir) { $MpvDir = $env:MPV_DIR }
if (-not $FfmpegDir) { $FfmpegDir = $env:FFMPEG_DIR }

if (-not $QtDir) { throw "Qt directory not set. Pass -QtDir C:\Qt\6.8.0\msvc2022_64" }
if (-not $MpvDir) { throw "libmpv directory not set. Pass -MpvDir C:\deps\mpv" }

$mpvInclude = Join-Path $MpvDir "include"
$mpvLib = Get-ChildItem -Path $MpvDir -Filter "mpv.lib" -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1
if (-not $mpvLib) { $mpvLib = Get-ChildItem -Path $MpvDir -Filter "libmpv.lib" -Recurse -ErrorAction SilentlyContinue | Select-Object -First 1 }
if (-not $mpvLib) { throw "mpv.lib not found in $MpvDir" }

Write-Host "Qt:     $QtDir"
Write-Host "libmpv: $($mpvLib.FullName)"
Write-Host "ffmpeg: $FfmpegDir"

cmake -S . -B $BuildDir -G "Visual Studio 17 2022" -A x64 `
    -DCMAKE_PREFIX_PATH="$QtDir" `
    -DMPV_INCLUDE_DIR="$mpvInclude" `
    -DMPV_LIBRARY="$($mpvLib.FullName)" `
    -DMSS_BUILD_APP=ON -DMSS_BUILD_TESTS=ON

cmake --build $BuildDir --config $Config --parallel

if (-not $SkipTests) {
    ctest --test-dir $BuildDir -C $Config --output-on-failure
}

$outDir = "dist\portable"
& (Join-Path $PSScriptRoot "package-portable.ps1") -BuildDir $BuildDir -Config $Config -MpvDir $MpvDir `
    -FfmpegDir $FfmpegDir -OutDir $outDir -Zip

Write-Host ""
Write-Host "Done. Portable build: $outDir"
Write-Host "Run: $outDir\mss-player.exe"
