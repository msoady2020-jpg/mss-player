# Build MSS Player on Windows (exact steps)

This document assumes a clean Windows 10/11 x64 machine. Nothing here needs a
Linux toolchain, MSYS2 or a browser runtime.

## 1. Visual Studio 2022 Build Tools

1. Download **Visual Studio 2022 Build Tools**:
   <https://visualstudio.microsoft.com/downloads/> → *Tools for Visual Studio*.
2. In the installer select the workload **Desktop development with C++**.
3. In *Individual components* make sure these are installed:
   - MSVC v143 x64/x86 build tools
   - Windows 10/11 SDK
   - C++ CMake tools for Windows

Verify in a **Developer PowerShell for VS 2022**:

```powershell
cl
cmake --version   # 3.21 or newer
```

## 2. Qt 6

Use the official online installer (<https://www.qt.io/download-qt-installer>) and
install:

- **Qt 6.8.x** → *MSVC 2022 64-bit* (this includes Widgets, OpenGLWidgets and Svg)
- **Qt Creator** is optional.

Record the path, typically `C:\Qt\6.8.0\msvc2022_64`. It must match the MSVC
compiler and the x64 architecture — do not mix MinGW Qt with an MSVC build.

## 3. libmpv (headers, import library, runtime DLL)

Download a **libmpv dev build for Windows x64** from the mpv project's Windows
builds: <https://sourceforge.net/projects/mpv-player-windows/files/libmpv/>.
Pick the newest `mpv-dev-x86_64-*.7z` (the *dev* archive, not the player).

Extract it so you have:

```
C:\deps\mpv\
├── include\mpv\client.h
├── include\mpv\render.h
├── include\mpv\render_gl.h
├── mpv-2.lib
└── mpv-2.dll
```

Notes:

- The dev archive is built with MinGW, but it exports the plain C API, so the
  `.lib` links fine from MSVC. If your archive only has `libmpv.dll.a`, generate
  an import library once:
  `lib /def:mpv.def /out:mpv-2.lib /machine:x64`.
- `mpv-2.dll` must sit next to `mss-player.exe` at runtime.

## 4. FFmpeg (probing, thumbnails, scene detection)

Download a Windows x64 build from <https://www.gyan.dev/ffmpeg/builds/>
(*ffmpeg-release-essentials.zip*) and extract it, for example to
`C:\deps\ffmpeg`. The app looks for `ffmpeg.exe` and `ffprobe.exe` in:

1. the directory of `mss-player.exe`,
2. `PATH`,
3. the directory passed at build time (`MSS_FFMPEG_DIR`).

## 5. Configure and build

```powershell
cd C:\src\mss-player
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="C:\Qt\6.8.0\msvc2022_64" `
  -DMPV_INCLUDE_DIR="C:\deps\mpv\include" `
  -DMPV_LIBRARY="C:\deps\mpv\mpv-2.lib"
cmake --build build --config Release --parallel
```

The build runs `windeployqt` automatically after linking, so
`build\Release\mss-player.exe` starts with the Qt DLLs beside it. Copy
`mpv-2.dll` there too if you run from the build folder:

```powershell
copy C:\deps\mpv\mpv-2.dll build\Release\
```

## 6. Tests

```powershell
ctest --test-dir build -C Release --output-on-failure
```

- `mss_core_tests` — 100+ unit tests, no Qt, no GPU.
- `mss_media_tests` — generates real clips with ffmpeg and checks probing,
  thumbnails, scene detection and library scanning.
- `mss_playback_smoke` — opens a generated clip through libmpv, plays it, seeks
  and verifies duration/size/decoder. Skips (exit 77) when libmpv is missing.

## 7. Portable build and installer

```powershell
powershell -ExecutionPolicy Bypass -File packaging\windows\build.ps1 `
  -QtDir "C:\Qt\6.8.0\msvc2022_64" -MpvDir "C:\deps\mpv" -FfmpegDir "C:\deps\ffmpeg"
```

That produces `dist\portable\` and `dist\MSS-Player-2.1.0-portable.zip`.
For the installer, install **Inno Setup 6** and run:

```powershell
& "${env:ProgramFiles(x86)}\Inno Setup 6\ISCC.exe" `
  /DAppVersion=2.1.0 /DSourceDir="$PWD\dist\portable" /DOutputDir="$PWD\dist" `
  packaging\windows\mss-player.iss
```

## 8. Continuous integration

`.github/workflows/windows.yml` does all of the above on `windows-latest`:
installs Qt, downloads the newest libmpv dev archive, configures, builds, runs
CTest, stages the portable folder, builds the installer and uploads both as
artifacts.

## Troubleshooting

| Symptom | Cause | Fix |
| --- | --- | --- |
| `Could not find Qt6` | wrong `CMAKE_PREFIX_PATH` | point it at `...\msvc2022_64`, not at `C:\Qt` |
| `mpv/client.h` not found | wrong `MPV_INCLUDE_DIR` | it must contain the `mpv` folder |
| App starts, video area stays black | `mpv-2.dll` missing | copy it beside the exe |
| `Hardware decoding unavailable` toast | GPU/driver rejected the decoder | expected: the player continues in software |
| No subtitles for Arabic files | legacy encoding | supported (Windows-1256 is detected), check the file loads in the subtitle panel |
| `windeployqt` not found | Qt bin not on `PATH` | add `C:\Qt\6.8.0\msvc2022_64\bin` |
