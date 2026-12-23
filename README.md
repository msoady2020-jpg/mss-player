# MSS Player — Native (C++20 · Qt 6 · libmpv · FFmpeg)

A real Windows-native media player built from the MSS Player 2.0.0 prototype: the
same Graphite Black / Amber Gold identity, the same Arabic and English copy, and
a playback engine that is not a browser.

```
mss-player/
├── CMakeLists.txt              build entry point (C++20, Qt optional, tests)
├── cmake/                      options, warnings, Qt wiring, packaging
├── include/mss/                public headers (core, media, subtitle, library, adaptive, settings, plugins)
├── src/core/                   portable core: JSON, strings, time, logging, paths, playback model, i18n
├── src/media/                  libmpv engine (runtime-loaded), ffprobe/ffmpeg helpers, hardware-decode policy
├── src/subtitle/               SRT/VTT/ASS/SSA/SubViewer parsing, Windows-1256 decoding, Arabic shaping
├── src/library/                SQLite library, organizer, scanner, folder watcher
├── src/adaptive/               hardware probe + adaptive engine + performance monitor
├── src/settings/               settings model with clamping and JSON persistence
├── src/plugins/                declarative plugin manifests (presets/themes, no native code)
├── src/app/                    Qt 6 UI (theme, widgets, pages, player, mini player)
├── resources/                  SVG icon set + MSS mark
├── tests/                      unit tests + real-media integration + playback smoke
├── packaging/windows/          build.ps1, package-portable.ps1, Inno Setup script
└── .github/workflows/          windows-latest CI that produces EXE artifacts
```

## What it does

- **Playback**: libmpv is loaded at runtime; open/play/pause/stop/seek, volume,
  speed, frame stepping, A-B loop, chapter and scene navigation, screenshots.
- **Audio and subtitles**: track selection, external subtitles, two subtitle
  tracks at once, timing offset, SRT/VTT/ASS/SSA/SubViewer, Windows-1256 Arabic
  files, RTL shaping and per-cue ASS styling.
- **Picture**: brightness/contrast/saturation/gamma/hue plus sharpen, denoise and
  deband stages that can each be switched off independently.
- **Library**: folder scanning, movie/series recognition from file names, posters,
  watch history, resume points, per-file settings and playlists in SQLite.
- **Adaptive engine**: probes CPU, RAM, GPU and display, then recommends a
  profile; it never changes anything without the UI showing it first.
- **Interface**: Arabic and English with real RTL layout, Cinema Mode, Mini
  Player, fullscreen, seek bar with thumbnail previews, quick settings panel,
  Simple/Advanced/Studio profiles.

## Build (Windows)

Full steps, including the exact Qt and libmpv packages: [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md).

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="C:\Qt\6.8.0\msvc2022_64" `
  -DMPV_INCLUDE_DIR="C:\deps\mpv\include" -DMPV_LIBRARY="C:\deps\mpv\mpv-2.lib"
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The build needs **Qt 6.2+ (Widgets, OpenGLWidgets, Svg)**, **libmpv** (client and
render headers plus the import library) and, at runtime, **mpv-2.dll** next to the
executable. FFmpeg's `ffmpeg.exe`/`ffprobe.exe` are used for metadata, thumbnails
and scene detection; the portable package copies them beside the app.

## Build without Qt (core only)

```bash
cmake -S . -B build -DMSS_BUILD_APP=OFF -DMSS_BUILD_TESTS=ON
cmake --build build -j8
ctest --test-dir build --output-on-failure
```

This builds and runs everything that does not need Qt: JSON, settings, subtitle
parsing and shaping, the organizer, SQLite library, adaptive engine, hardware
decode policy, the ffprobe/ffmpeg helpers and the playback model.

## Status

Read [docs/STATUS.md](docs/STATUS.md) before trusting any feature list. It states
what was compiled and executed here, what is written but only buildable on
Windows, and what is deliberately not implemented yet.

## Licence and third parties

MSS Player's own code is provided as-is for the MSS project. Third-party
components and their licences are listed in [docs/THIRD_PARTY.md](docs/THIRD_PARTY.md).
libmpv and FFmpeg are dynamically linked and shipped as separate binaries.

---

## بالعربي

**MSS Player** نسخة Windows أصلية مبنية بـ C++20 وQt 6 وlibmpv، وليست نسخة ويب
داخل WebView. الواجهة تحمل نفس هوية MSS (Graphite Black + Amber Gold)، وتدعم
العربية والإنجليزية مع اتجاه RTL حقيقي، ووضع السينما، والمشغّل المصغّر، وشريط
تقدّم بمعاينة صور.

- **المحرك**: libmpv يُحمَّل وقت التشغيل، مع تسريع عتادي وتراجع تلقائي لبرمجي.
- **الترجمة**: SRT/VTT/ASS/SSA، ملفات Windows-1256 العربية، تشكيل عربي صحيح،
  ترجمتان في نفس الوقت، وإزاحة زمنية.
- **المكتبة**: فهرسة المجلدات، تمييز أفلام/مسلسلات، سجل مشاهدة، استكمال من حيث
  توقفت، وإعدادات لكل ملف في SQLite.
- **المحرك التكيّفي**: يفحص المعالج والذاكرة وكارت الشاشة والدقة ثم يقترح إعدادات،
  وكل تحسين قابل للإيقاف وحده.

خطوات البناء على ويندوز بالتفصيل في [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md)،
وحالة ما تم بناؤه واختباره فعلاً في [docs/STATUS.md](docs/STATUS.md).
