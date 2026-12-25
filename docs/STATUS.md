# MSS Player - build and test status

This file is the honest ledger. It separates what was **compiled and executed**, what is **written but only buildable on Windows**, and what is **deliberately not implemented**.

Last updated: 2026-12-25. Two environments matter:

- **Linux x86-64, g++ 11.4, CMake 3.22, FFmpeg 8.1** - no Qt 6, no libmpv runtime. This is where the core library and its 184 tests run.
- **windows-latest on GitHub Actions** - the only place the Qt UI compiles and runs. Every claim below marked "proved by running" comes from a screenshot or a log line produced there.

## 1. Proved by running (CI, screenshots and logs kept on the `ci-artifacts` branch)

| Area | Evidence |
| --- | --- |
| The UI builds and displays | Screenshots of every page in English and in Arabic RTL, taken by the app itself in a capture pass |
| Enhancement control | Settings capture shows the four-way choice with its hint; the player-bar button names the mode it is in |
| Live chain swap | A ten-second countdown drawn over the playing picture, then a frame before and after that differ (PSNR 26.9 dB on one held frame) with the position logged at every step |
| Scaler and filter read-back | mpv reports `ewa_lanczossharp` and the `lavfi` unsharp value it was handed, so the chain is applied rather than merely requested |
| Frame-rate measurement | `estimated-vf-fps` sampled across all four modes - and all four read 25.000 on the software renderer, which is the measurement saying the runner cannot answer the question |
| Chapter marks and skip | Chapters read from the file and drawn on the seek bar; PgUp/PgDn skip |
| Settings round-trip | The settings file the app writes after a run is parsed by the proof step (volume, upscale mode, shader mode) |
| Core library | 184 tests, 0 failures, including the subtitle engine, organizer, library, adaptive engine and settings clamping |

## 2. Code only - written, compiled on Windows, not yet photographed or measured

| Area | What is missing |
| --- | --- |
| Zoom, pan and the fill cycle | The transform is mpv's own `video-zoom` / `video-pan-x/y`; the wiring to the panel row and to the keys has not been captured in a proof run |
| The upscale gate | The chain is held off when the picture is not wider than the source; the proof shrinks the window and logs the state, and that capture has not yet been read back |
| Intro skip that learns | Needs a proof that plays two files from one folder and shows the second offering the first one's window |
| Next-episode prompt | Requires a queue with more than one file; not exercised by any proof run |
| "What is new" line | Keyed to a build tag; the relaunch proof that shows it appears once per build has not yet produced its count file |
| Self-check revert | Measures the produced rate against the file's rate and returns to the previous mode; not exercised, because the software renderer keeps up with every mode |
| Subtitle sync keys, jump ladder, wheel, focus guard | Simple key bindings and event handlers; no proof step covers them |

## 3. Not implemented, on purpose

Skins, 3D, DVD and Blu-ray menus, recording, an equaliser, accounts, telemetry, ads. Each exists in a player this one is measured against, and each makes a player heavier without making it better at watching.

## 4. Limits of the evidence

- The CI runner has no GPU: llvmpipe keeps up with every chain at 360p, so its frame rates say nothing about a real machine.
- A shader that compiles there proves the source is intact, not that it runs well.
- The intro skip learns one window per folder, so a series that changes its opening mid-season gets one wrong offer.
- Numbers in this file are copied from artifacts, never estimated. Where a number could not be read, the artifact says so rather than showing a zero.
