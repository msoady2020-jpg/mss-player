# MSS Player — build and test status

This file is the honest ledger. It separates three things that are easy to
confuse: what was **compiled and executed**, what is **written but only buildable
on Windows**, and what is **not implemented**.

Last updated: 2026-12-23. Environment used for verification: Linux x86-64,
g++ 11.4, CMake 3.22, FFmpeg 8.1 (system), no Qt 6, no libmpv runtime, no MSVC.

## 1. Built and executed here

| Area | Evidence |
| --- | --- |
| Portable core (JSON, strings, time, logging, paths, i18n, playback model, settings) | `mss_core` library compiled with `-Wall -Wextra -Wpedantic` |
| Subtitle engine (SRT/VTT/ASS/SSA/SubViewer, Windows-1256, Arabic shaping, cue lookup, A-B, dual tracks) | unit tests, including cp1256 and lam-alef ligature cases |
| Organizer (movies, series, SxxEyy, 3x07, multi-episode, Arabic titles, editions, samples) | unit tests, including the six cases the old native starter used |
| Library (SQLite schema, upsert, progress/resume, favorites, playlists, history, per-file settings, folders) | unit tests against real SQLite files, plus reopen-persistence test |
| Adaptive engine (hardware probe parsing, load estimation, recommendations, perf monitor) | unit tests on real `/proc` data and synthetic GPU names |
| Hardware-decode policy (auto-safe → retry → software fallback) | unit tests for each transition |
| FFmpeg probing, thumbnails, preview strips, scene detection | `mss_media_tests`: generates real MP4 clips with ffmpeg, probes them (320×240, ~3 s, mpeg4+aac), extracts thumbnails, detects a real scene cut, scans them into SQLite |
| Settings (JSON round-trip, clamping of untrusted values, corrupt file fallback, import/export) | unit tests |
| Plugin manifests (validation, capability allow-list, directory loading) | unit tests |
| Full test run | `ctest`: `mss_core_tests` 112 tests, `mss_media_tests` passes, `mss_playback_smoke` skipped (no libmpv here) |

## 2. Written, but not compiled or run in this environment

| Area | Why it could not be verified here | What it needs |
| --- | --- | --- |
| Qt 6 UI (`src/app/**`): theme, widgets, pages, player HUD, seek bar, subtitle overlay, mini player, settings | Qt 6 development packages and a GL stack are not installed; the UI was syntax-checked file by file against Qt 6.2 headers with `moc`, but **not linked and never displayed** | `docs/BUILD_WINDOWS.md` |
| `MpvVideoWidget` (OpenGL render path) | needs OpenGL headers and a GPU context | Windows build + a real video |
| `Icons.cpp` (SVG tinting) | needs the Qt Svg development package | Windows build |
| libmpv engine (`MpvEngine`) | compiles against the vendored headers; **no libmpv runtime exists here**, so no playback happened | `mss_playback_smoke` on Windows |
| Installer and portable packaging | Inno Setup and windeployqt are Windows-only | CI job or a Windows machine |
| GitHub Actions workflow | never executed | push the repository / run the workflow manually |

Consequences to keep in mind: the Qt layer may still need small compile fixes on
the first Windows build, and the first real playback test is the CI smoke test.

## 3. Deliberately not implemented

- **AI upscaling** — no model, no inference runtime. The picture pipeline has
  named stages (sharpen/denoise/deband) and a plugin manifest capability for
  presets, but nothing claims to upscale with a neural network.
- **Real HDR output** — the app reads HDR metadata and can tone-map through mpv,
  but there is no HDR display negotiation, no scRGB/ST.2084 output path and no
  measurement. It is reported as metadata, not as a feature.
- **Android app** — not started. The architecture is prepared for it
  (`docs/PLATFORMS.md`), the app itself does not exist.
- **Plugin code execution** — manifests are declarative (presets/themes) only.
  No native code is loaded from plugins.
- **Network streaming / DLNA** — a DLNA browser is implemented in 2.2.0 (SSDP
  discovery + SOAP browse, `include/mss/library/Dlna.h`). It is code-only: it has
  never been run against a real media server. Chromecast is not built.
- **Subtitle OCR from image-based subtitles (PGS/VobSub)** — not implemented. It needs an OCR runtime (Tesseract) and real PGS/VobSub samples to test against; neither exists in this environment, so it is deferred rather than half-built.
- **Audio passthrough (bitstreaming)** — implemented in 2.2.0 as an option (`audio-spdif` for AC3/EAC3/DTS/TrueHD). Not verified on a receiver here.

- **Automatic picture enhancement** — added in 2.2.1. On open the file's
  resolution (library record, else ffprobe) is compared with the display: below
  720p or below half the screen height the shaders and sharpen turn on, 720-1079p
  gets sharpen only, 1080p and above are left untouched. Setting: Auto (default),
  Always, Off. A line in the player HUD names what is active. On the software
  rasterizer the shader pass is skipped and only sharpening is applied. The
  decision itself is unit-tested; the mpv side is code-only here.

- **Audio**: opens at 100%, the slider goes to 150% and mpv is allowed the same
  ceiling; above 100% an `alimiter` stage keeps the peaks from clipping. "Boost
  quiet audio" adds dynamic normalization, "Night mode" lifts dialogue, trims the
  low end and tames peaks. The chain itself is unit-tested; whether it sounds
  right on a given receiver is not something this environment can hear.
- **Default player**: the app registers its ProgIDs, capabilities and Open-with
  entries under HKCU and opens the Windows default-apps page. Windows does not
  let an app make itself the default, so the user still picks it there.
- **Sleep timer**: stop playback, suspend or shut down after 15-120 minutes.
- **Per-file state**: volume and speed are remembered per file; the preferred
  audio language is remembered per series.
- **Cinema Vault**: bookmarks with a note and a still frame, stored in SQLite,
  jump on double-click, exportable as text.
- **Quality Passport**: a per-file ffprobe report with a compatibility score and
  suggested settings, saved under `passports/` in the data folder.
- **Toolbox**: convert, extract audio, extract frames, contact sheet, subtitle
  fix, integrity check and batch rename with a preview. All local ffmpeg.
- **Rescue Mode**: when mpv refuses a file the player retries lighter profiles,
  offers to remember the one that worked, and writes a report when all fail.
- **Phone remote**: a local HTTP page with a PIN (off by default). No internet.
- **Black bars**: cropdetect on request, applied through mpv's `video-crop`.

## 4. Known limitations

- The seek-bar preview thumbnails are generated on demand by ffmpeg; the first
  hover over a long file can take a moment while the frame is written to cache.
- Scene detection shells out to ffmpeg and reads its log; on very long files it
  is slow by nature (it decodes the video), so it is user-triggered.
- The organizer previews and applies moves/renames from Settings ("Organize
  library") with an explicit Apply step; it updates the library database after a
  successful move. It has only been exercised on the test suite, not on a large
  real library.
- The mini player reparents the player widget; on some drivers this recreates the
  GL context (a short black flash) when switching modes.
- Arabic UI strings come from the reference dictionary (257 keys) and are
  complete; any new native-only string falls back to English.
