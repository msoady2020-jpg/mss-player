# MSS Player

A native Windows video player in C++20 with Qt 6 and libmpv, with FFmpeg for probing and thumbnails and SQLite for the library. Fully offline: no account, no telemetry, no ads, and nothing about your viewing leaves the machine. The interface is Arabic and English with real right-to-left layout, and the app is built to stay light enough for a weak laptop.

## Running it on Windows

The player is portable: unzip the folder and run `mss-player.exe` from inside it. Nothing is installed and nothing has to be installed first - Qt, libmpv, ffmpeg, the MSVC runtime and a software OpenGL fallback all ship in the same folder, so a machine that has never had a media player or a codec pack can run it.

**Keep the exe with the rest of the folder.** A lone `mss-player.exe` copied somewhere else does not start: Windows reports a missing `Qt6Widgets.dll`, because the DLLs and the `plugins` folder beside it are what make it run. To update, replace `mss-player.exe` and leave everything else where it is.

Open a file three ways, all of them without a keyboard: the **Open File** button on Home, dropping a file or a folder on the window, or double-clicking a file once the player is the one Windows opens it with. A file it cannot read does not close the player: the picture area says which file failed and why, with a Dismiss button, and opening a good file afterwards clears it.

## The one idea

**The quality enhancement is a switch you press while the video is playing.** A ten-second countdown runs over the picture you are watching, then the filter chain changes under it: no closing the file, no seeking, no reload. The app then measures the frame rate it is actually producing and tells you, in Arabic or English, when a mode is too heavy for your machine, going back to the one that was keeping up.

| Mode | What it does | Honest cost |
| --- | --- | --- |
| Off | The safe scaler (ewa_lanczossharp) and a light sharpen, sized to the machine | Cheapest |
| Light | One CNN pass: the upscale without the restore pass | For weak devices |
| Anime | Anime4K chain: clamp, restore, upscale | Costs frames; made for animation |
| Live action | FSRCNNX x2 8-0-4-1 | Heaviest; invents texture, turns banding into pattern, makes compression blocks worse on badly encoded files |

Two rules keep it honest:

- **It only runs when the picture is bigger than the file.** At a window no wider than the source the chain would invent pixels and throw them away, so it is held off and says so in the log rather than on screen.
- **It debands first.** The deband pass runs ahead of the shaders, because gradients are what make a compressed episode look cheap and a shader would otherwise sharpen the bands into patterns. It is applied to the picture, not written into your settings, so turning the chain off restores exactly what you had.

The shader sources are compiled into the executable, so a bare exe has the feature with nothing to install beside it.

## Watching

- Play, pause, stop, speed from 0.5x to 2.0x, single-frame stepping, A-B loop.
- Chapters read from the file and drawn on the seek bar; PgUp and PgDn to skip them.
- A jump ladder: 10 s on the arrows, a minute with Shift, five minutes with Ctrl.
- Theatre mode, mini player, fullscreen, always on top, and a sleep timer that stops playback, sleeps the computer or shuts it down when it runs out.
- Thumbnail previews on the seek bar.

## Picture

- The four enhancement modes above, from a button in the player bar that always names the mode it is in, or from Settings.
- Automatic picture: a soft file gets sharpened, a good file is left alone. Deband and denoise are added only on a machine the probe says can carry them.
- Manual knobs in the quick panel: sharpen, denoise, deband, brightness, contrast, saturation, gamma.
- Zoom on the picture with a minus and a plus (or Ctrl with the wheel), pan on Alt with the arrows, a fit / fill / stretch / original cycle, and one key back to normal.
- Tone mapping for HDR sources, chosen from five modes (auto, BT.2390, Mobius, Reinhard, clip). The probe detects HDR10, HLG and Dolby Vision and the quality passport reports which one a file is.
- A before/after wipe that pauses, captures the same frame with the picture stages on and off, then restores both the picture and the play state.

## Sound

- Volume from 0 to 150%, with a limiter above 100% and a warning when the signal can clip.
- Night mode: lifts dialogue, cuts the low end and tames peaks, in one switch.
- Volume boost: dynamic normalization that raises quiet files and leaves loud ones alone.
- Audio track choice, audio delay, and passthrough for a receiver.
- A live spectrum analyzer in the audio panel.

**What the sound section does not have yet:** the engine already builds a 10-band equalizer, bass and treble shelves and a dialogue lift, all unit-tested, and all of them can be set only by editing the settings file. There is no panel that sets them. That panel is the next sound work, and it is a UI job, not a DSP job.

## Subtitles

- Two subtitle tracks at once.
- Timing offset on H and G, with the number on screen, plus size, position and delay in the subtitles panel.
- SRT, VTT, ASS and SSA, SubViewer, and Windows-1256 Arabic files, with RTL shaping.
- Per-cue ASS styling, and sidecar files next to the video picked up automatically.

## Series

- Continue watching and resume from where you stopped.
- A next-episode prompt in the last ten seconds, cancelled by one tap.
- An intro skip that learns one window per series folder: from a chapter named like an opening when the file has one, otherwise from your own skip. A learned window is offered once, and kept for the series only if you take it.

## Library

- Folder scanning and folder watching, film and series recognition, posters, watch history.
- Search and sort, favorites, playlists, bookmarks.
- Per-file volume and speed remembered, so a quiet film stays loud next time.
- Browsing a DLNA server on the local network.
- A quality passport per file: what the file is, whether the machine can play it, and what to expect, written to a text file you can read.

## Tools

A Toolbox page, each job one ffmpeg command with a progress bar, cancel and a log:

- Convert a file to another format: H.264 video and AAC audio in the container you pick.
- Extract the audio track to MP3 or FLAC.
- Extract frames, one every five seconds.
- Build a contact sheet: a grid of stills from the file.
- Fix a subtitle file: re-encode it and shift its timing.
- Check a file's integrity by decoding it end to end.
- Batch rename with a preview of every old and new name before anything moves.

## Phone remote

An optional local web page with a PIN, off by default, so a phone on the same network can control playback.

## Interface

- Arabic and English, with real RTL layout rather than a translated menu.
- High contrast mode, and a Graphite Black / Amber Gold palette throughout.
- A shortcut list in the app, grouped by playback, seeking, subtitles, audio and picture.

**Not wired yet:** Settings has an interface profile switch (Simple, Advanced, Studio). It is stored and nothing reads it, so it changes nothing on screen.

## What it deliberately does not do

No skins, no 3D, no DVD or Blu-ray menus, no recording, no accounts, no telemetry, no ads. Every one of those exists in a player this one is compared to, and every one of them makes a player heavier without making it better at watching.

## Limits, said plainly

- **The enhancement is limited by your GPU.** The build machine has no GPU that runs the shaders, so performance numbers from CI mean nothing about yours. The number that matters is the one the app measures on your machine, which is why the self-check exists.
- **The intro skip learns one window per folder.** A series that changes its opening mid-season gets one wrong offer, which you can ignore; the offer then stops for that series.
- **The CI builds on a software renderer** (llvmpipe), so a chain that runs there proves it compiles, not what it costs.
- **No HDR file is played in CI.** Tone mapping is wired to mpv and its modes are selectable, but no proof run has played an HDR source.
- **No proof run uses a real GPU**, so hardware decoding is reported by the self-test, not asserted by it.
- Anything in [docs/STATUS.md](docs/STATUS.md) marked as not proven has not been photographed or measured in a run, and is listed there rather than claimed here.

## Build (Windows)

Full steps, including the exact Qt and libmpv packages: [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md).

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="C:\Qt\6.8.0\msvc2022_64" `
  -DMPV_INCLUDE_DIR="C:\deps\mpv\include" -DMPV_LIBRARY="C:\deps\mpv\mpv-2.lib"
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The build needs **Qt 6.2+ (Widgets, OpenGLWidgets, Svg)**, **libmpv** (client and render headers plus the import library) and, at runtime, **mpv-2.dll** next to the executable. FFmpeg's `ffmpeg.exe` is used for metadata, thumbnails, scene detection and every Toolbox job; the portable package copies it beside the app.

## Build without Qt (core only)

```bash
cmake -S . -B build -DMSS_BUILD_APP=OFF -DMSS_BUILD_TESTS=ON
cmake --build build -j8
ctest --test-dir build --output-on-failure
```

This builds and runs everything that does not need Qt: JSON, settings, subtitle parsing and shaping, the organizer, the SQLite library, the adaptive engine, hardware decode policy, the ffprobe/ffmpeg helpers, the audio filter chain and the playback model.

## CI

`.github/workflows/windows.yml` builds on `windows-latest`, runs the 184 unit tests, then runs the app itself and keeps what it produced: screenshots of every page in both languages, an enhancement before/after pair with a PSNR number, a live chain swap with the playback position at every step, a gate check that starts from a known mode and shrinks the window, a before/after comparison that reads back the frame index of both halves, a frame-rate pass over all four modes, an A/V drift measurement, a per-stage cost measurement, an icon and desktop-shortcut check, a playback self-test, and a relaunch check that the "what is new" line appears once per build. A green step is not the same as a proven claim: the artifacts are the evidence, and where an artifact is missing or reads zero the claim is not proven.

Artifacts land on the `ci-artifacts` branch; failures land on `ci-failure` with the build log.

## Licences and third parties

MSS Player's own code is provided as-is for the MSS project. Third-party components are listed in [docs/THIRD_PARTY.md](docs/THIRD_PARTY.md); libmpv and FFmpeg are dynamically linked and shipped as separate binaries.

The shader sources embedded in the executable carry their own licences, and their texts ship inside the binary next to them in `resources/shaders/`:

- **Anime4K** (bloc97) - MIT.
- **FSRCNNX x2 8-0-4-1** (igv) - LGPL-3.0. It is embedded as source, not linked, and its licence text travels with it.

---

## بالعربي

**MSS Player** مشغّل فيديو أصلي لويندوز، مبني بـ C++20 وQt 6 وlibmpv، ويعمل بالكامل دون اتصال: بلا حساب، بلا تتبّع، بلا إعلانات. الواجهة عربي وإنجليزي باتجاه صحيح من اليمين لليسار، والبرنامج متعمّل إنه يفضل خفيف على الأجهزة الضعيفة.

**الفكرة:** تحسين الجودة زرار بتدوسه والفيديو شغّال. عدّاد عشر ثوانٍ بيظهر فوق الصورة، وبعدها سلسلة الفلاتر بتتغيّر تحتها بدون ما تقفل الملف أو ترجّع للوراء، والبرنامج بيقيس معدّل الإطارات بنفسه ويقولك لما الوضع يكون تقيل على جهازك ويرجع للوضع اللي كان ماشي.

أربع أوضاع: **مقفول**، **خفيف**، **أنيمي** (Anime4K)، و**أفلام ومسلسلات** (FSRCNNX، الأتقل). وبيشتغل بس لما الصورة تكون أكبر من الملف، وبيعمل معالجة التدرجات قبل التكبير.

فيه كمان: مكتبة ومسح مجلدات وبوسترات وسجل مشاهدة، ترجمات مزدوجة وتزامن بمفتاحين، مقدمة بتتعلّم وتخطّيها، الحلقة اللي بعدها، تكبير وتحريك وطرق ملء الشاشة، مؤقّت نوم، ريموت بالموبايل على نفس الشبكة، وصفحة **أدوات** بتعمل تحويل واستخراج صوت وإطارات وورقة مصغّرات وإصلاح ترجمات وفحص ملف وإعادة تسمية دفعة واحدة.

**اللي لسه ناقص بصراحة:** المعادل الصوتي وتحسين الباس والتربل ووضوح الحوار موجودين في المحرك ومختبَرين، بس مفيش لوحة بتظبطهم من الواجهة لحد الآن - بيتظبطوا بتعديل ملف الإعدادات بس. ولوحة الصوت دي هي الشغل اللي بعده.

**ما بيعملهوش:** مفيش سكينات، ولا 3D، ولا قوائم DVD، ولا تسجيل.

**حدوده:** التحسين محدود بقوة كارت الشاشة، والتجارب الآلية بتتم على معالج رسومات برمجي فأرقامها مش مقياس لجهازك، والـHDR متظبّط بس لسه ما اتجرّبش على ملف HDR حقيقي.

خطوات البناء في [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md)، وحالة كل ميزة بالتفصيل في [docs/STATUS.md](docs/STATUS.md).
