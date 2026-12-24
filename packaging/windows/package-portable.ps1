# Builds the portable MSS Player folder: exe + Qt runtime + libmpv + MSVC runtime.
#
# The folder must run on a machine that has nothing installed: no Qt, no Visual
# C++ redistributable, no ffmpeg. Every dependency is copied next to the exe and
# the result is verified before the script reports success.
#
# Usage:
#   powershell -ExecutionPolicy Bypass -File packaging\windows\package-portable.ps1 `
#       -BuildDir build -Config Release -MpvDir deps\mpv -OutDir dist\portable [-Zip]
param(
    [string]$BuildDir = "build",
    [string]$Config = "Release",
    [string]$MpvDir = "deps\mpv",
    [string]$OutDir = "dist\portable",
    [string]$FfmpegDir = "",
    [string]$ShaderDir = "",
    [string]$Windeployqt = "",
    [switch]$Zip
)

$ErrorActionPreference = "Stop"

function Find-Exe([string]$name) {
    $candidates = @(
        (Join-Path $BuildDir "$Config\$name.exe"),
        (Join-Path $BuildDir "$name.exe")
    )
    foreach ($candidate in $candidates) { if (Test-Path $candidate) { return (Resolve-Path $candidate).Path } }
    throw "Could not find $name.exe under $BuildDir. Build first: cmake --build build --config $Config"
}

function Resolve-Windeployqt {
    if ($Windeployqt -and (Test-Path $Windeployqt)) { return (Resolve-Path $Windeployqt).Path }
    if ($env:QT_ROOT_DIR) {
        $candidate = Join-Path $env:QT_ROOT_DIR "bin\windeployqt.exe"
        if (Test-Path $candidate) { return (Resolve-Path $candidate).Path }
    }
    if ($env:Qt6_DIR) {
        $candidate = Join-Path (Split-Path -Parent (Split-Path -Parent $env:Qt6_DIR)) "bin\windeployqt.exe"
        if (Test-Path $candidate) { return (Resolve-Path $candidate).Path }
    }
    $command = Get-Command windeployqt -ErrorAction SilentlyContinue
    if ($command) { return $command.Source }
    throw "windeployqt not found. Install Qt 6 and set QT_ROOT_DIR, or pass -Windeployqt <path>."
}

function Copy-MsvcRuntime([string]$destination) {
    # The MSVC CRT folder is named after the toolset (VC143, VC145, ...), and the
    # runner's Visual Studio version decides which one exists, so search instead
    # of guessing a name.
    $roots = @()
    if ($env:VCToolsRedistDir) { $roots += (Join-Path $env:VCToolsRedistDir "x64") }
    foreach ($base in @("$env:ProgramFiles", "${env:ProgramFiles(x86)}")) {
        if (-not $base) { continue }
        $roots += (Get-ChildItem (Join-Path $base "Microsoft Visual Studio\*\VC\Redist\MSVC\*\x64") -Directory `
                -ErrorAction SilentlyContinue | Sort-Object FullName -Descending | ForEach-Object { $_.FullName })
    }
    $crtFolders = @()
    foreach ($root in $roots) {
        if (-not (Test-Path $root)) { continue }
        $crtFolders += (Get-ChildItem $root -Directory -Filter "Microsoft.VC*.CRT" -ErrorAction SilentlyContinue |
            ForEach-Object { $_.FullName })
    }
    $wanted = @("vcruntime140.dll", "vcruntime140_1.dll", "msvcp140.dll", "msvcp140_1.dll", "msvcp140_2.dll",
        "msvcp140_atomic_wait.dll", "msvcp140_codecvt_ids.dll", "concrt140.dll")
    $copied = @()
    foreach ($folder in $crtFolders) {
        if (-not (Test-Path (Join-Path $folder "vcruntime140.dll"))) { continue }
        foreach ($name in $wanted) {
            $source = Join-Path $folder $name
            if (Test-Path $source) {
                Copy-Item $source (Join-Path $destination $name) -Force
                $copied += $name
            }
        }
        if ($copied.Count -gt 0) { break }
    }
    if ($copied.Count -gt 0) { Write-Host ("MSVC runtime bundled from " + $folder + ": " + ($copied -join ", ")) }
    foreach ($required in @("vcruntime140.dll", "vcruntime140_1.dll", "msvcp140.dll")) {
        if (-not (Test-Path (Join-Path $destination $required))) {
            throw "The MSVC runtime is incomplete: $required is missing. Searched: $($crtFolders -join '; ')"
        }
    }
}

$exe = Find-Exe "mss-player"
if (Test-Path $OutDir) { Remove-Item $OutDir -Recurse -Force }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
Copy-Item $exe (Join-Path $OutDir "mss-player.exe") -Force

# libmpv runtime. The dev archive ships libmpv-2.dll; the app loads either name.
$mpvDll = Get-ChildItem -Path $MpvDir -Filter "*.dll" -Recurse -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -in @("mpv-2.dll", "libmpv-2.dll") } | Select-Object -First 1
if (-not $mpvDll) { throw "libmpv runtime DLL (mpv-2.dll / libmpv-2.dll) not found in $MpvDir." }
# Ship it under the name the upstream dev archive uses, which is also the name
# on the user's machine. The app searches mpv-2.dll, libmpv-2.dll, mpv-1.dll
# and libmpv.dll, so either name loads; only one copy is needed.
Copy-Item $mpvDll.FullName (Join-Path $OutDir "libmpv-2.dll") -Force

# The Vulkan loader. libmpv-2.dll is built without delay-load imports, so every
# one of its imports is resolved when Windows loads it, and vulkan-1.dll is the
# only import that is not on every Windows install. Without it LoadLibrary fails
# with error 126 and the app has no engine at all - which is exactly the crash
# one user hit with the DLL sitting right there in the folder. It is the LunarG
# runtime loader, MIT/Apache-2.0, redistributable; its license ships beside it.
$vulkan = Join-Path $PSScriptRoot "redist\vulkan-1.dll"
if (-not (Test-Path $vulkan)) {
    $vulkan = $null
    $candidates = @((Join-Path $MpvDir "vulkan-1.dll"), (Join-Path $env:SystemRoot "System32\vulkan-1.dll"))
    foreach ($candidate in $candidates) {
        if (Test-Path $candidate) { $vulkan = (Resolve-Path $candidate).Path; break }
    }
}
if ($vulkan) {
    Copy-Item $vulkan (Join-Path $OutDir "vulkan-1.dll") -Force
    Write-Host "vulkan loader bundled: $vulkan"
} else {
    throw "vulkan-1.dll is missing. Put it in packaging\windows\redist or pass -MpvDir with a folder that has it."
}
$vulkanLicense = Join-Path $PSScriptRoot "redist\VulkanRT-License.txt"
if (Test-Path $vulkanLicense) { Copy-Item $vulkanLicense (Join-Path $OutDir "VulkanRT-License.txt") -Force }

# FFmpeg helper (optional but needed for probing, thumbnails and the toolbox).
# Only ffmpeg.exe ships: it prints the same container and stream header that
# ffprobe reports as JSON, so the second 105 MB binary bought nothing here.
if ($FfmpegDir) {
    if (-not (Test-Path (Join-Path $FfmpegDir "ffmpeg.exe"))) {
        throw "FFmpeg is incomplete: ffmpeg.exe is missing from $FfmpegDir"
    }
    $found = Get-ChildItem -Path $FfmpegDir -Filter "ffmpeg.exe" -Recurse -ErrorAction SilentlyContinue |
        Select-Object -First 1
    if ($found) { Copy-Item $found.FullName (Join-Path $OutDir "ffmpeg.exe") -Force }
}

# Qt runtime, deployed by the windeployqt that belongs to the Qt used to compile.
$windeploy = Resolve-Windeployqt
Write-Host "windeployqt: $windeploy"
& $windeploy --release --no-translations --no-system-d3d-compiler --dir $OutDir `
    (Join-Path $OutDir "mss-player.exe")
if ($LASTEXITCODE -ne 0) { throw "windeployqt failed with exit code $LASTEXITCODE" }

# windeployqt scatters plugin folders next to the exe; collect them under
# plugins\ so qt.conf has one predictable location.
$pluginDirs = @("platforms", "styles", "imageformats", "iconengines", "tls", "networkinformation", "generic",
    "sqldrivers")
$pluginRoot = Join-Path $OutDir "plugins"
New-Item -ItemType Directory -Force -Path $pluginRoot | Out-Null
foreach ($dir in $pluginDirs) {
    $from = Join-Path $OutDir $dir
    if (Test-Path $from) { Move-Item $from (Join-Path $pluginRoot $dir) -Force }
}

# Tell Qt where its plugins are, whatever the working directory is.
$qtConf = "[Paths]`r`nPrefix = .`r`nPlugins = plugins`r`nTranslations = .`r`n"
Set-Content -Path (Join-Path $OutDir "qt.conf") -Value $qtConf -Encoding ASCII -NoNewline

# mpv user shaders (upscaling) travel next to the exe.
if ($ShaderDir -and (Test-Path $ShaderDir)) {
    $shaderTarget = Join-Path $OutDir "shaders"
    New-Item -ItemType Directory -Force -Path $shaderTarget | Out-Null
    Copy-Item (Join-Path $ShaderDir "*") $shaderTarget -Force
    Write-Host ("Shaders bundled: " + ((Get-ChildItem $shaderTarget).Count))
}

# windeployqt drops the redistributable installer; the DLLs themselves are what
# this folder needs.
Remove-Item (Join-Path $OutDir "vc_redist.x64.exe") -Force -ErrorAction SilentlyContinue
Copy-MsvcRuntime $OutDir

# Portable marker + docs
New-Item -ItemType File -Force -Path (Join-Path $OutDir "portable.txt") | Out-Null
Copy-Item "README.md" (Join-Path $OutDir "README.md") -Force -ErrorAction SilentlyContinue

# ---- verification: nothing may be missing ------------------------------
$required = @(
    "mss-player.exe", "qt.conf", "libmpv-2.dll", "vulkan-1.dll", "opengl32sw.dll",
    "Qt6Core.dll", "Qt6Gui.dll", "Qt6Widgets.dll", "Qt6OpenGLWidgets.dll", "Qt6Svg.dll",
    "vcruntime140.dll", "vcruntime140_1.dll", "msvcp140.dll",
    "plugins\platforms\qwindows.dll"
)
$missing = @()
foreach ($item in $required) {
    if (-not (Test-Path (Join-Path $OutDir $item))) { $missing += $item }
}
if ($missing.Count -gt 0) { throw ("The portable folder is incomplete, missing: " + ($missing -join ", ")) }

$coreDll = Join-Path $OutDir "Qt6Core.dll"
$qtVersion = (Get-Item $coreDll).VersionInfo.FileVersion
$exeVersion = (Get-Item (Join-Path $OutDir "mss-player.exe")).VersionInfo.FileVersion
$files = Get-ChildItem $OutDir -Recurse -File
$total = [math]::Round((($files | Measure-Object -Property Length -Sum).Sum / 1MB), 1)
$exeHash = (Get-FileHash (Join-Path $OutDir "mss-player.exe") -Algorithm SHA256).Hash

$info = @(
    "MSS Player portable build",
    "exe version:      $exeVersion",
    "Qt runtime:       $qtVersion",
    "mpv runtime:      $($mpvDll.Name)",
    "vulkan loader:    $(if (Test-Path (Join-Path $OutDir 'vulkan-1.dll')) { 'vulkan-1.dll' } else { 'MISSING' })",
    "files:            $($files.Count)",
    "size:             $total MB",
    "mss-player.exe SHA256: $exeHash",
    "",
    "File list:",
    ($files | ForEach-Object { "  " + $_.FullName.Substring((Resolve-Path $OutDir).Path.Length + 1) })
)
Set-Content -Path (Join-Path $OutDir "build-info.txt") -Value ($info -join "`r`n") -Encoding UTF8
Write-Host ($info -join "`n")

if ($Zip) {
    $version = "0.0.0"
    if (Test-Path "CMakeLists.txt") {
        $line = Select-String -Path "CMakeLists.txt" -Pattern "VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)" | Select-Object -First 1
        if ($line) { $version = $line.Matches[0].Groups[1].Value }
    }
    $zipPath = Join-Path (Split-Path -Parent $OutDir) "MSS-Player-$version-portable.zip"
    if (Test-Path $zipPath) { Remove-Item $zipPath -Force }
    Compress-Archive -Path (Join-Path $OutDir "*") -DestinationPath $zipPath
    Write-Host "Portable archive: $zipPath ($([math]::Round((Get-Item $zipPath).Length / 1MB, 1)) MB)"
}

Write-Host "Portable folder ready: $OutDir"
