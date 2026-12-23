# Architecture

The project is split so that playback, data and presentation can change
independently. Nothing in `include/mss/**` or `src/{core,media,subtitle,library,
adaptive,settings,plugins}` includes a Qt header.

```
        ┌──────────────────────────── Qt 6 UI (replaceable) ───────────────────────────┐
        │ MainWindow · Home · Library · Playlists · Settings · PlayerPage · MiniPlayer │
        └───────────────▲───────────────────────────────▲──────────────────────────────┘
                        │ signals/slots                 │ direct calls
        ┌───────────────┴──────────┐        ┌───────────┴─────────────┐
        │ app::Application         │        │ ui::EngineBridge        │
        │ (services, paths, i18n)  │        │ (thread hop for events) │
        └───────┬─────────┬────────┘        └───────────▲─────────────┘
                │         │                             │
   ┌────────────▼──┐  ┌───▼──────────────┐   ┌──────────┴──────────────┐
   │ library::     │  │ settings::       │   │ media::IPlayerEngine    │
   │ Repository    │  │ SettingsStore    │   │  └ media::MpvEngine     │
   │ Scanner       │  │                  │   │      (libmpv, dlopen)   │
   │ Organizer     │  │ core::I18n       │   │ media::MediaProbe       │
   │ FolderWatcher │  │ core::Playback-  │   │ media::Thumbnailer      │
   │ (SQLite)      │  │ Model            │   │ media::SceneDetector    │
   └───────────────┘  └──────────────────┘   └─────────────────────────┘
```

## Layers

1. **core** — no OS or UI dependencies beyond the C++ standard library and
   `std::filesystem`: JSON DOM, UTF-8/time/string helpers, logging, path and file
   scanning, the bilingual dictionary (229 keys, generated from the React
   reference), the playback model (queue, repeat, A-B loop, resume rules).
2. **media** — the engine boundary. `IPlayerEngine` is a plain C++ interface with
   an observer; `MpvEngine` implements it on top of libmpv's client API, loaded
   with `LoadLibrary`/`dlopen` so a missing `mpv-2.dll` is an error message, not a
   crash. `HwDecPolicy` decides hardware/software transitions without mpv.
   `MediaProbe`, `Thumbnailer` and `SceneDetector` wrap `ffprobe`/`ffmpeg`.
3. **subtitle** — parsers for SRT/VTT/ASS/SSA/SubViewer, encoding detection
   (UTF-8/UTF-16/Windows-1256), Arabic shaping into presentation forms, cue
   lookup, delay, clamping and merging for dual subtitles.
4. **library** — SQLite schema (media, folders, playlists, history, per-file
   settings), the organizer that turns file names into movie/series metadata, the
   scanner that probes and stores, and a polling folder watcher.
5. **adaptive** — hardware probe (Win32/DXGI on Windows, `/proc` on Linux), the
   recommendation engine (pure function) and a performance monitor that can
   suggest disabling heavy picture stages.
6. **settings / plugins** — clamped JSON settings, and declarative plugin
   manifests with a capability allow-list.
7. **app** — Qt 6 Widgets. The theme carries the reference tokens, icons are the
   same 44 SVGs tinted at paint time, and the player is a `QOpenGLWidget` that
   renders libmpv frames so Qt overlays (HUD, subtitles) stay on top.

## Threading

- libmpv runs its own event thread inside `MpvEngine`; snapshots are copied under
  a mutex and handed to `EngineBridge`, which marshals to the GUI thread with a
  queued invocation. Widgets are only touched on the GUI thread.
- Folder scanning and ffmpeg helpers are synchronous calls; the UI calls them
  from user actions (add folder, refresh, hover preview) and never blocks on
  playback.
- SQLite uses one connection with `FULLMUTEX` and a busy timeout.

## Failure behaviour

- Missing libmpv → the app opens, the player shows why, no crash.
- Broken file → mpv reports `MPV_END_FILE_REASON_ERROR`, the UI shows the error
  overlay and keeps the library usable.
- Hardware decoder failure → one retry with `auto-safe`, then a permanent
  software fallback with a toast; the fallback is never retried in a loop.
- Corrupt settings/database → defaults are used and a warning is logged; the
  database is migrated by `user_version`.

## Extending

- **New engine** (Android Media3, AVFoundation): implement `IPlayerEngine` and
  select it in `Application`. Nothing else changes.
- **New UI** (Qt Quick, Compose): the core layers are Qt-free and already used by
  the tests.
- **New plugin capability**: add it to `PluginManifest::knownCapabilities()` and
  apply it in the owning layer; manifests cannot execute code.
