# MSS Player - feature status

This file is the honest ledger. One row per feature, its state in the program, where the code is, and whether a CI run proves it. It replaces the older "code only" label, because "code only" hid the difference between a feature a person can reach, one that needs a key, one that exists only in the engine, and one that is not there.

Last updated: 2026-12-29, against `5bd00e2`.

## The five states

| State | Meaning |
| --- | --- |
| **tap** | Reachable from the UI: a button, a menu item, a knob, a row in Settings. |
| **key only** | Works, but the only way to reach it is a keyboard shortcut. |
| **engine only** | Implemented and unit-tested, with no control anywhere in the UI. Reachable, if at all, by editing `settings.json` by hand. |
| **absent** | Not implemented. |
| **deliberate** | Not implemented on purpose, and listed in the README as such. |

"CI proof" is a step name from `.github/workflows/windows.yml` that produces an artifact. A green step is not a proof by itself: where the artifact reads zero, or the step does not exercise the feature, the row says so.

Two environments matter:

- **Linux x86-64, g++ 11.4, CMake 3.22, FFmpeg 8.1** - no Qt 6, no libmpv runtime. This is where the core library and its 184 tests run.
- **windows-latest on GitHub Actions** - the only place the Qt UI compiles and runs. Every "CI proof" below comes from there.

## Player and picture

| Feature | State | Code | CI proof |
| --- | --- | --- | --- |
| Play, pause, seek | tap | `PlayerPage::togglePlayPause`, `seekBy`; `MpvEngine` | Scripted playback check: position advances in `selftest.json` |
| Stop | tap (play cluster) + key | `PlayerPage::stopPlayback`; `MpvEngine::stop` | controls proof: `stop playing=0`, and the bar clears to 0:00 |
| Speed 0.5x - 2.0x | tap | `PlayerPage` speed menu, `nudgeSpeed` | none |
| Frame stepping | tap (Picture panel, only while paused) + key | `PlayerPage::stepFrame`; `MpvEngine::stepFrame`; `frameStepPending` | controls proof: +0.040 s forward, +0.040 s forward, -0.040 s back, then a back step with the picture running and three taps in a row, with the app still answering after both. Two faults lived here: backward stepping sent mpv's forward command until the proof caught it, and the button froze the player because it asked for a precise backward seek synchronously from the drawing thread, with no limit on how many could stack. It now pauses first, asks asynchronously, allows one step at a time, and the button stays dead until the step lands |
| A-B loop | tap (seek row, shows A / A-B / off) + key | `PlayerPage::toggleAbLoop`; `SeekBar::setLoopRange` | controls proof: state 1, then 2, then 0 across three taps |
| Chapters, marks and skip | tap (chevrons at the ends of the seek row, and the marks on the bar) + key (PgUp/PgDn) | `SeekBar::setChapters`; `PlayerPage::skipChapter` | controls proof: one chapter forward (to 30.000 s) and one back, against a file built with four chapters |
| Jump ladder | tap (four chips in the seek row: -5m, -1m, +1m, +5m) + keys | `PlayerPage::jumpBy`; `MainWindow::installShortcuts` | controls proof: +60.000 s and -60.000 s inside a two-minute file |
| Theatre, mini, fullscreen, always on top | tap + key | `PlayerPage::setCinema`, `setFillScreen`; `MainWindow::toggleMiniPlayer`, `toggleFullscreen`, `applyAlwaysOnTop` | fullscreen proof: the whole frame, letterboxed at 1.00x, with the subtitle inside the picture - windowed 1028x578 in 1028x711, fullscreen 1024x576 in 1024x768, and the step reads the pixels: the top band of the capture must be black. It was broken twice over: the fit was Cover (mpv panscan, which crops), and the zoom was sent to mpv as a power of two, so "1.00x" asked for 2x |
| Sleep timer: stop playback, sleep or shut down | tap | `PlayerPage::startSleepTimer`; `media::SleepTimer` | none |
| Seek bar thumbnails | tap (passive) | `media::Thumbnailer`; `SeekBar` | none |
| Enhancement modes: Off / Light / Anime / Live | tap (four named buttons at the top of the picture panel, the cycling bar button, and Settings) + key `E` | `PlayerPage::setEnhancementMode`, `cycleEnhancement`, `updateQualityRow`, `materializeShaders`, `applyShaders` | swap proof; settings captures in both languages. The cycling button's label used to be squeezed to "hance: O" in a narrow window, which is why the modes looked absent; the four names are now on the picture, and the label cannot be clipped |
| Ten-second countdown before the swap | tap (automatic once a mode is chosen) | `PlayerPage::startEnhancementCountdown` | `swap-countdown.png` |
| Self-check and revert when a mode is too slow | automatic | `PlayerPage::startEnhancementSelfCheck` | none: the software renderer keeps up with every mode, so the revert never fires there |
| Upscale gate: no chain when the picture is not wider than the file | automatic | `PlayerPage::applyShaders` gate branch | swap proof, which from `f492b84` sets Off first and shrinks the window; runs before that fix proved nothing |
| Automatic picture decision (sharpen, deband, denoise by machine budget) | automatic | `media::decidePicture`, `budgetFor`; `PlayerPage::refreshAutoPicture` | none |
| Manual picture knobs: sharpen, denoise, deband, brightness, contrast, saturation, gamma | tap (picture panel) | `PlayerPage::buildPicturePanel`, `applyPicture`; `MpvEngine::setPicture` | options proof counts what a 40-step drag costs: 40 applies, 280 mpv property writes (7 per step for a filter knob, 1 for an equaliser knob, against 16 for every step before the cache) |
| Zoom by tapping + and - in the picture panel | tap | `PlayerPage::setZoom`, `nudgeZoom`; `MpvEngine::setFitMode` | zoom proof: three taps take `zoom.txt` from 1.000000 to 1.300000, the readout on the bar reads 1.30x, and the capture shows the picture zoomed while the window and the bar stay put. The factor is sent to mpv as log2(zoom), because mpv's `video-zoom` is a power of two: sending the factor straight through made every 1.00x a 2x zoom |
| Pan the zoomed picture | tap (panel) + keys | `PlayerPage::panBy` | none |
| Fit / fill / stretch / original | tap (panel) | `PlayerPage::cycleFit` | none |
| Tone mapping choice for HDR | tap (Settings) | `Pages.cpp` tone combo; `MpvEngine::setPicture` (`tone-mapping`, `hdr-compute-peak`) | none: no HDR file is played in CI |
| HDR kind detection (HDR10, HLG, Dolby Vision) | tap (inside the passport) | `media::MediaProbe`; `QualityPassport` | none |
| Before/after wipe on one frame | tap (bar button) + key | `PlayerPage::startCompare`; `CompareOverlay` | compare step: `compare-frames.txt` carries a verdict and the frame index of both halves, and the step fails unless it reads `status=ok` with the two frames within one of each other (last run: `status=ok with_chain=109 without_chain=109`) |

## Sound

| Feature | State | Code | CI proof |
| --- | --- | --- | --- |
| Volume 0-150% with limiter and clipping warning | tap (slider) | `media::buildAudioFilterChain`; `PlayerPage::setVolume` | Scripted playback check: 150% and back to 100% in `selftest.json` |
| Night mode | tap (Settings and key) | `buildAudioFilterChain`; `Pages.cpp` night mode toggle | none |
| Volume boost (dynamic normalization for quiet files) | tap (Settings) | `buildAudioFilterChain` (`dynaudnorm`); `Pages.cpp` volume boost | none |
| Audio track choice, audio delay | tap (audio panel) | `PlayerPage::buildAudioPanel`; `MpvEngine::setAudioTrack` | none |
| Audio passthrough | tap (Settings) | `Pages.cpp` passthrough toggle | none |
| Spectrum analyzer | tap (audio panel) | `media::SpectrumAnalyzer`; `SpectrumWidget` | none |
| 10-band equalizer | engine only | `buildAudioFilterChain`; `Settings::eq`, loaded at `Settings.cpp` and applied at `MpvEngine` | none: no widget writes the ten bands |
| Bass and treble shelves (-12..+12 dB) | engine only | `buildAudioFilterChain`; `Settings::bassDb`, `trebleDb` | none: no widget writes them |
| Dialogue lift (+3 dB at 2.5 kHz) | engine only | `buildAudioFilterChain`; `Settings::dialogueBoost` | none: no widget writes it |
| Loudness normalization against a target | absent | - | - |

## Subtitles

| Feature | State | Code | CI proof |
| --- | --- | --- | --- |
| Two subtitle tracks at once | tap (subtitles panel) | `PlayerPage::setSecondarySubtitle`; `SubtitleOverlay` | none |
| Timing offset on H / G, and a knob | tap + key | `PlayerPage::nudgeSubtitleDelay`; `Pages.cpp` delay knob | none |
| Size, position, delay | tap (Settings) | `Pages.cpp` subtitle section | none |
| SRT, VTT, ASS, SSA, SubViewer, Windows-1256, RTL shaping | automatic | `subtitle::SubtitleParser`, `ArabicShaper` | Scripted playback check: Arabic sidecar visible in `selftest.json`; 40+ unit tests |
| Sidecar loading and per-cue ASS styling | automatic | `SubtitleParser`; `SubtitleOverlay` | as above |

## Series

| Feature | State | Code | CI proof |
| --- | --- | --- | --- |
| Continue watching, resume | tap (Home) | `Repository::continueWatching`; `Settings::autoResume` | none |
| Next-episode prompt | tap (prompt) | `PlayerPage::maybeOfferNextEpisode` | none: needs a queue with more than one file |
| Intro skip from a chapter named like an opening | tap (prompt) + key `O` | `PlayerPage::introWindow` | none |
| Intro skip learned from your own jump, offered once | tap (prompt) | `PlayerPage::rememberIntroWindow`, `maybeOfferIntroSkip` | none |

## Library

| Feature | State | Code | CI proof |
| --- | --- | --- | --- |
| Folder scanning and folder watching | tap (Settings, Library) | `library::LibraryScanner`, `FolderWatcher` | 20+ unit tests; no UI proof |
| Film and series recognition, posters, watch history | tap (Library) | `library::Organizer`; `Repository`; `Thumbnailer` | unit tests only |
| Search, sort, favorites | tap (Library) | `LibraryPage`; `Repository::setFavorite` | none |
| Playlists | tap (rail) | `PlaylistsPage`; `Repository` | none |
| Bookmarks and the vault panel | tap (bar button) | `library::Bookmarks`; `PlayerPage::showVaultPanel` | none |
| Per-file volume and speed | automatic | `PerFileStore`; `PlayerPage::queuePerFileSave` | none |
| Media Info: file, resolution, frame rate, duration, decoder, dropped frames, engine | tap (info panel) | `PlayerPage::buildInfoPanel`, updated from the snapshot in `applySnapshot` | zoom proof, second capture: reads 640x360, 25.000, 0:40 for the file that is playing |
| Quality passport per file | tap (info panel) | `PlayerPage::showPassport`; `media::buildPassport` | none |
| DLNA browsing | tap (Library) | `app::DlnaClient`; `library::Dlna` | none |
| Rescue mode: retry a file that will not open | automatic | `media::RescueMode`; `PlayerPage` open path | none |

## Tools

All of these are one page, reached from the rail. **None of them has ever been run in a
CI step.** That is not the same as "unprovable": they are untested, which means they
probably do not work, and they are listed here as broken until a run says otherwise.

| Feature | State | Code | CI proof |
| --- | --- | --- | --- |
| Convert video and audio | tap | `media::buildToolboxArgs` (Convert); `ToolsPage::runTask` | none |
| Extract the audio track | tap | `buildToolboxArgs` (ExtractAudio) | none |
| Extract frames, one every five seconds | tap | `buildToolboxArgs` (ExtractFrames) | none |
| Contact sheet | tap | `buildToolboxArgs` (ContactSheet, `tile=`) | none |
| Subtitle fix: re-encode and shift | tap | `buildToolboxArgs` (SubtitleFix) | none |
| Integrity check by decoding to null | tap | `buildToolboxArgs` (IntegrityCheck) | none |
| Batch rename with a preview | tap | `media::planBatchRename`; `ToolsPage::applyRename` | unit tests only |

## Remote and interface

| Feature | State | Code | CI proof |
| --- | --- | --- | --- |
| Phone remote: local page with a PIN | tap (Settings, off by default; listens on every interface while it is on) | `app::RemoteServer`; `RemoteControl` | none |
| Toasts: the app's only feedback channel | automatic | `ui::ToastHost`; `showToast` | zoom proof: three taps on + produce one card reading 1.30x, just above the bar, clear of the picture |
| The offline badge | static label | `MainWindow::buildTitleBar`; `offlineBadge` / `offlineHint` | none: it is a label, not a measurement. It says NO ACCOUNT - NO TELEMETRY, and its tooltip names the only two network users - the phone remote and the DLNA browser - both off until turned on |
| Arabic and English with RTL layout | tap (Settings) | `core::I18n`, `I18nData`; `Theme` | screenshots of every page in both languages |
| Interface profiles: Simple, Advanced, Studio | absent (the row was removed from Settings) | `Settings::uiMode` is still read and written so old settings files keep their value, and nothing acts on it | - |
| High contrast | tap (Settings) | `Theme::setHighContrast` | none |
| Shortcut list in the app | tap (bar button) | `PlayerPage::buildShortcutsPanel` | none |
| Hardware decoding with software fallback | tap (Settings) + automatic | `media::HwDecPolicy`; `MpvEngine` | self-test records `hwdecActive`; the runner has no GPU, so it reads software |
| Settings import, export and reset | tap (Settings) | `SettingsStore`; `Pages.cpp` | none |
| Logging toggle | tap | `Settings::logging`; `Application.cpp:60` closes the log file when it is off | none |
| File associations and default player | tap (Settings) | `platform::FileAssociations`; `FileAssociationWriter` | icon and shortcut step |
| Desktop shortcut | tap (Settings) | `platform::DesktopShortcut` | icon and shortcut step |

## Deliberately absent

Skins, 3D, DVD and Blu-ray menus, screen recording, accounts, telemetry, ads. Each exists in a player this one is measured against, and each makes a player heavier without making it better at watching.

## What CI proves, and what it does not

Proven by an artifact from a run: the app builds, starts, paints video, loads an Arabic sidecar subtitle, moves the position, reaches 150% volume and back, visits Settings, shows every page in both languages, changes the picture with the enhancement chain, draws the countdown, swaps the chain under a playing picture, reads back the scaler and filter values mpv was handed, measures frame rate per mode, measures A/V drift and per-stage cost, proves zoom by tapping the buttons a thumb would tap (with the readout on the bar and Media Info in the same captures), writes a compare verdict with the frame index of both halves, taps stop, the frame steps, the A-B loop, the four jumps and the chapter chevrons on a file built with real chapters and checks the numbers each one moved, writes an installer, a portable archive, an icon and a desktop shortcut.

Not proven, though the code exists: everything marked "none" above. The largest gaps are the upscale gate (one CI step, and the runs before `f492b84` did not exercise it), the self-check revert (the software renderer never loses frames), the whole Toolbox page (untested rather than unprovable), the quick panel and its knobs, pan, intro skip and next episode, and anything that needs a GPU or an HDR file.

## Reachable only by keyboard

None of the controls a person reaches for while watching is key-only any more.
Stop, frame stepping, the A-B loop, the jump ladder and the chapter steps all
have a tap, and each one is proved by the controls proof tapping it. The key
bindings remain for anyone who wants them; they are no longer the only way in.

## What the last night fixed, and how each one is proved

- Fullscreen letterboxes the whole frame at 1.00x and the subtitle sits on the
  picture, once. Two faults: the fit was Cover (mpv's panscan crops to fill), and
  the zoom was sent as a factor where mpv expects log2, so "1.00x" was 2x. Proved
  by `--fullscreen-proof`, which also reads the pixels: the top band of the
  capture has to be black, and the record has to show mpv's own subtitles off.
- mpv was drawing every subtitle a second time on top of the player's, in its own
  style. mpv's are off; a screenshot that asks for subtitles turns them on for
  the length of the capture.
- A video with a .srt of the same name beside it hung the app. The subtitle was
  added from the snapshot handler, on the turn where the video output is being
  configured on that same thread, with synchronous mpv calls. It is now added
  400 ms after the picture starts, through mpv_command_async, and the visibility
  switch is asynchronous too. Proved by the fullscreen proof opening a clip that
  carries a real sidecar: `alive_after_open=1`, `alive_after_sidecar=1`, cues on
  screen in the window, in fullscreen and after coming back.
- Every mouse move over the picture wrote a line to the log file - open, write,
  close, on the drawing thread. Gone.
- A slider drag re-sent all sixteen picture properties, filter chain included,
  once per pixel moved. Only what changed goes to mpv now, and the chain only
  when the set of filters changes.
- A file the player cannot read showed mpv's own sentence - "Loading failed." -
  with no mention of which file. It now says which file failed and why, with a
  Dismiss button, and opening a good file afterwards clears it. Proved by
  `--bad-file-proof`, which hands the bad file over as a command-line path (the
  road Explorer's double-click takes): `error_shown=1`,
  `error_text=not-really-a-video.mp4 unrecognized file format`, `alive=1`, then
  `after_good_error_shown=0` and `after_good_playing=1` with a real clip.
- The toast card was measured before its wrapped labels knew the width they wrap
  at, so a two-line message arrived in a one-line card and lost its second line -
  which is what the bad-file message looked like in the first capture. Cards are
  measured at the width they are drawn at.
- The upscaler could do nothing and say nothing, four ways over. It was applied
  during the pass that opens the file, where there is no snapshot yet - so the
  size gate compared against zero and could never run, and on a 720p file the
  synchronous mpv reconfigure froze the player (CI hung two frames in). The
  control said "Anime" whatever the truth was. mpv reads a shader list back even
  when the driver will not compile it, so "accepted and dead" looked like
  "running". And a machine without a hardware decoder was told "PLAYBACK FAILED"
  over a film that was playing, because the software-decode fallback was reported
  as an error. All four are fixed and proved by `--enhance-state-proof`:
  `wide_picture=1280x720 host=1028` gives `wide_running=0` and
  `wide_label=Enhance: Anime (not running)`, then `small_picture=640 host=1028`
  gives `small_running=1` with the chain back on its own. What CI cannot answer is
  whether his graphics driver compiles the chain at all; the log now records
  which of the three states each file landed in.
- Switching files made mpv end the old one with "video output initialization
  failed" while the new one was being set up, and the panel stayed up over the new
  episode. An error about a file that is no longer on screen is now only logged,
  and a panel the picture disproves - playing, position moving - comes down by
  itself.
- The interface did work nobody asked for, twenty to fifty times a second: the
  play button re-rendered its icon from SVG on every snapshot, ten labels were
  set to the text they already had, the subtitle overlay (the widest widget on
  the player) repainted over the whole picture, and the spectrum analyzer was
  asked for a window every 40 ms of every video whether or not its panel was on
  screen. Measured, `--options-proof`: a forty-step slider drag cost 1283 ms of
  synchronous interface work, 40 picture applies and 280 mpv property writes
  before; 0 ms, 1 apply and 7 writes after. Measured, `--ui-latency-proof`: the
  interface answered a requested turn in 1 ms at worst before and 0 ms after -
  on a headless runner with no GPU, so that probe does not reproduce what he
  feels on his machine and is not offered as proof that the heaviness is gone.

## Limits of the evidence

- The CI runner has no GPU: llvmpipe keeps up with every chain at 360p, so its frame rates say nothing about a real machine.
- A shader that compiles there proves the source is intact, not that it runs well.
- The intro skip learns one window per folder, so a series that changes its opening mid-season gets one wrong offer.
- Numbers in this file are copied from artifacts, never estimated. Where a number could not be read, the row says "none" rather than showing a zero.
