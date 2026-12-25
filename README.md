# MSS Player

A native Windows video player in C++20 with Qt 6 and libmpv. Fully offline: no account, no telemetry, no ads, and nothing about your viewing leaves the machine.

What makes it different from the players it is measured against is one idea: **the quality enhancement is a switch you press while the video is playing.** A ten-second countdown runs over the picture you are watching, then the filter chain changes under it - no closing the file, no seeking, no reload. The app also measures its own frame rate after the switch and tells you, in Arabic or English, when a mode is too heavy for your machine, going back to the one that was keeping up.

## The enhancement, as it is

Four modes, chosen from a button in the player bar that always names the mode it is in:

| Mode | What it does | Honest cost |
| --- | --- | --- |
| Off | The safe scaler (ewa_lanczossharp) and a light sharpen, sized to the machine | Cheapest |
| Light | One CNN pass: the upscale without the restore pass | For weak devices |
| Anime | Anime4K chain: clamp, restore, upscale | Costs frames; made for animation |
| Live action | FSRCNNX x2 8-0-4-1 | Heaviest; invents texture, turns banding into pattern, makes compression blocks worse on badly encoded files |

Two rules keep it honest:

- **It only runs when the picture is bigger than the file.** At a window no wider than the source the chain would invent pixels and throw them away, so it is held off and says so in the log rather than on screen.
- **It debands first.** The deband pass runs ahead of the shaders, because gradients are what make a compressed episode look cheap and a shader would otherwise sharpen the bands into patterns. It is applied to the picture, not written into your settings, so turning the chain off restores exactly what you had.

## Everything else

- **Playback**: play/pause, speed, frame stepping, A-B loop, chapters with marks on the seek bar, jump ladder (10 s, 30 s, 1 min, 5 min), screenshots, theatre and mini modes.
- **Subtitles**: two tracks at once, timing offset on H and G with the number on screen, SRT/VTT/ASS/SSA/SubViewer, Windows-1256 Arabic files, RTL shaping, per-cue ASS styling.
- **Series**: continue watching, resume from where you stopped, a next-episode prompt in the last ten seconds, and an intro skip that learns one window per series folder - from a chapter named like an opening when the file has one, otherwise from your own skip.
- **Picture**: zoom on the picture with a minus and a plus (or Ctrl with the wheel), pan on Alt with the arrows, and a fit / fill / stretch / original cycle, all with one key back to normal.
- **Discovery**: a quick panel over the picture for the things you change mid-episode, and a shortcut list grouped by playback, seeking, subtitles, audio and picture.
- **Library**: folder scanning, film/series recognition, posters, watch history, per-file settings and playlists in SQLite.
- **Interface**: Arabic and English with real RTL layout, quick panel over the picture, thumbnail previews on the seek bar.

## What it deliberately does not do

No skins, no 3D, no DVD or Blu-ray menus, no recording, no equaliser, no accounts, no telemetry, no ads. Every one of those exists in a player this one is compared to, and every one of them makes a player heavier without making it better at watching.

## Limits, said plainly

- **The enhancement is limited by your GPU.** The build machine has no GPU that runs the shaders, so performance numbers from CI mean nothing about yours. The number that matters is the one the app measures on your machine, which is why the self-check exists.
- **The intro skip learns one window per folder.** A series that changes its opening mid-season gets one wrong offer, which you can ignore; the offer then stops for that series.
- **The CI builds on a software renderer** (llvmpipe), so a chain that runs there proves it compiles, not what it costs.
- Anything marked "code only" in [docs/STATUS.md](docs/STATUS.md) has not been photographed or measured in a run yet, and is listed there rather than claimed here.

## Build (Windows)

Full steps, including the exact Qt and libmpv packages: [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md).

```powershell
cmake -S . -B build -G "Visual Studio 17 2022" -A x64 `
  -DCMAKE_PREFIX_PATH="C:\Qt\6.8.0\msvc2022_64" `
  -DMPV_INCLUDE_DIR="C:\deps\mpv\include" -DMPV_LIBRARY="C:\deps\mpv\mpv-2.lib"
cmake --build build --config Release --parallel
ctest --test-dir build -C Release --output-on-failure
```

The build needs **Qt 6.2+ (Widgets, OpenGLWidgets, Svg)**, **libmpv** (client and render headers plus the import library) and, at runtime, **mpv-2.dll** next to the executable. FFmpeg's `ffmpeg.exe` is used for metadata, thumbnails and scene detection; the portable package copies them beside the app.

## Build without Qt (core only)

```bash
cmake -S . -B build -DMSS_BUILD_APP=OFF -DMSS_BUILD_TESTS=ON
cmake --build build -j8
ctest --test-dir build --output-on-failure
```

This builds and runs everything that does not need Qt: JSON, settings, subtitle parsing and shaping, the organizer, SQLite library, adaptive engine, hardware decode policy, the ffprobe/ffmpeg helpers and the playback model.

## CI

`.github/workflows/windows.yml` builds on `windows-latest`, runs the 184 unit tests, then proves behaviour by running the app: screenshots of every page in both languages, an enhancement before/after pair with a PSNR number, a live chain swap with the playback position logged at every step, a gate check with the window shrunk below the source, a frame-rate pass over all four modes, and a relaunch check that the "what is new" line appears once per build. Artifacts land on the `ci-artifacts` branch; failures land on `ci-failure` with the build log.

## Licences and third parties

MSS Player's own code is provided as-is for the MSS project. Third-party components are listed in [docs/THIRD_PARTY.md](docs/THIRD_PARTY.md); libmpv and FFmpeg are dynamically linked and shipped as separate binaries.

The shader sources embedded in the executable carry their own licences, and their texts ship inside the binary next to them in `resources/shaders/`:

- **Anime4K** (bloc97) - MIT.
- **FSRCNNX x2 8-0-4-1** (igv) - LGPL-3.0. It is embedded as source, not linked, and its licence text travels with it.

---

## بالعربي

**MSS Player** مشغّل فيديو أصلي لويندوز، مبني بـ C++20 وQt 6 وlibmpv، ويعمل بالكامل دون اتصال: بلا حساب، بلا تتبّع، بلا إعلانات.

الفكرة التي تميّزه: **تحسين الجودة زرار بتدوسه والفيديو شغّال.** عدّاد عشر ثوانٍ بيظهر فوق الصورة اللي بتتفرج عليها، وبعدها سلسلة الفلاتر بتتغيّر تحتها - بدون ما تقفل الملف أو ترجّع للوراء. والبرنامج بيقيس معدّل الإطارات بنفسه بعد التغيير ويقولك بالعربي لما الوضع يكون تقيل على جهازك، ويرجع للوضع اللي كان ماشي.

أربع أوضاع: **مقفول** (التكبير الآمن وشوية حدة)، **خفيف** (مرحلة واحدة، للأجهزة الضعيفة)، **أنيمي** (سلسلة Anime4K)، و**أفلام ومسلسلات** (FSRCNNX، الأتقل، وبيخترع تفاصيل).

قاعدتان تحكمانه: بيشتغل بس لما الصورة تكون أكبر من الملف فعلاً، وبيعمل معالجة التدرجات (deband) قبل التكبير.

**حدوده، بصراحة**: التحسين محدود بقوة كارت الشاشة، والتجارب الآلية بتتم على معالج رسومات برمجي فأرقامها مش مقياس لجهازك - الرقم الحقيقي هو اللي البرنامج بيقيسه عندك.

ما بيعملهوش: مفيش سكينات، ولا 3D، ولا قوائم DVD، ولا تسجيل، ولا معادل صوتي.

خطوات البناء في [docs/BUILD_WINDOWS.md](docs/BUILD_WINDOWS.md)، وحالة ما تم بناؤه واختباره فعلاً في [docs/STATUS.md](docs/STATUS.md).
