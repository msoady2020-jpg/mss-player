# Platforms: Windows now, Android next

## Windows (implemented)

- MSVC 2022 x64, Qt 6 Widgets, libmpv via `mpv-2.dll`, FFmpeg CLI helpers.
- Video output through libmpv's OpenGL render API into a `QOpenGLWidget`, with a
  window-embedding fallback when the render API is absent.
- Data in `%APPDATA%\MSS\mss-player` (installed) or beside the executable
  (`--portable`, detected by `portable.txt`).
- Installer (Inno Setup) and portable ZIP produced by CI.

## Android (planned, not started)

The Windows work was structured so the Android app does not require a rewrite.

**What already carries over unchanged**

| Layer | Android readiness |
| --- | --- |
| `core` (JSON, strings, time, i18n, playback model, settings) | pure C++20, no OS calls beyond `std::filesystem` |
| `subtitle` (parsers, Windows-1256, Arabic shaping, cue logic) | pure C++, no UI dependency |
| `library` (SQLite schema, organizer, scanner) | SQLite compiles for arm64; paths come from `AppPaths` |
| `adaptive` | the probe has a portable fallback; Android would add `Build.SOC_MODEL`/`MediaCodecList` input |
| `settings` / `plugins` | JSON only |

**What needs an Android-specific implementation**

1. **Engine** — implement `IPlayerEngine` twice-over: either libmpv for Android
   (mpv-android ships `libmpv.so`) with a `Surface`-based video output, or
   Media3/ExoPlayer behind the same interface. The UI does not know which.
2. **UI** — Qt Quick (QML) rather than Widgets, because Android has no widget
   toolkit; the theme tokens (`ui::Theme` colours, fonts, spacing) and the i18n
   dictionary are reused as data.
3. **Storage** — `AppPaths` must resolve to `filesDir`/`cacheDir`, and the folder
   scanner must go through `ContentResolver`/SAF trees instead of raw paths.
4. **Background playback** — a foreground service plus media session; the core
   `PlaybackModel` already separates queue/repeat/resume from the engine.
5. **Packaging** — AAB with 16 KB page alignment, per-ABI libmpv, and the same
   version string as the desktop build.

**Deliberate constraints kept for Android**

- No code in the UI layer holds playback state; it lives in `PlaybackModel`.
- No Qt types in the engine or data layers, so the Qt Quick UI is optional.
- No hard-coded Windows paths; everything goes through `AppPaths`.
- Thumbnails are files in a cache directory, not platform-specific stores.

## Linux (incidental)

The core, the tests and the FFmpeg helpers build and run on Linux today (that is
how they were verified). The Qt UI targets Windows first; a Linux desktop build
only needs the Qt 6 packages and a libmpv runtime, and is not part of this
delivery.
