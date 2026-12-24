# Third-party components

| Component | Version / source | Licence | How it is used |
| --- | --- | --- | --- |
| **libmpv / mpv** | client + render headers vendored from <https://github.com/mpv-player/mpv> (`include/mpv/`); runtime `mpv-2.dll` supplied by the developer | mpv is GPLv2+/LGPLv2.1+; the client headers carry a permissive ISC-style notice (see each header) | playback engine, loaded at runtime with `LoadLibrary`/`dlopen` |
| **SQLite** | amalgamation 3.51.0, <https://sqlite.org/> (`third_party/sqlite`) | public domain | library database |
| **Qt 6** | 6.2+ (Widgets, OpenGLWidgets, Svg) | LGPLv3 / commercial | user interface, SVG icons |
| **FFmpeg** | `ffmpeg.exe` / `ffprobe.exe` from a Windows build (gyan.dev) or the system build | LGPL/GPL depending on the build | metadata probing, thumbnails, scene detection — invoked as separate processes |
| **IBM Plex fonts** | optional, installed by the user or the packaging step | SIL Open Font License 1.1 | UI typography; the app falls back to Segoe UI/Consolas when absent |
| **MSS icon set** | derived from the MSS Player 2.0.0 prototype (`src/components/Icons.tsx`) | project asset | 44 SVG icons and the MSS aperture mark |

## Notes

- libmpv and FFmpeg are **not** statically linked. They are separate binaries, so
  their licences stay independent of this codebase, and replacing them does not
  require a rebuild of the player.
- `third_party/mpv/README.md` and `third_party/sqlite/README.md` record the
  provenance and the upgrade rule for the vendored files.
- The Qt runtime is deployed by `windeployqt` into the portable folder and the
  installer; LGPL obligations (notices, relinking) apply to redistribution.
- No telemetry, analytics or crash-reporting SDK is included, by design.

## Bundled runtimes and assets

| Component | Where it comes from | Licence | Notes |
| --- | --- | --- | --- |
| **FFmpeg** (`ffmpeg.exe`) | gyan.dev essentials build, fetched by the Windows workflow | GPL v3 (the build enables GPL components) | Runs as a separate process for probing, thumbnails, preview strips, scene detection and the audio spectrum tap. Distributed unmodified next to the exe. `ffprobe.exe` is not shipped: the probe reads the header `ffmpeg -i` already prints. |
| **Anime4K shaders** (`shaders/*.glsl`) | github.com/bloc97/Anime4K | MIT | Optional upscaling shaders, off by default. The licence text ships as `shaders/LICENSE-Anime4K.txt`. |
| **MSVC runtime** (`vcruntime140*.dll`, `msvcp140*.dll`) | the Visual Studio redistributable that built the app | Microsoft redistributable terms | Copied next to the exe so the user installs nothing. |
| **Qt 6** | official Qt binaries | LGPL v3 | Deployed by `windeployqt` from the exact Qt that compiled the app. |
| **libmpv / mpv** | mpv-player-windows libmpv dev archive | GPLv2+ / LGPLv2.1+ | `mpv-2.dll` next to the exe. |
