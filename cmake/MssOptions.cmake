option(MSS_BUILD_APP "Build the Qt 6 desktop application" ON)
option(MSS_BUILD_TESTS "Build unit and integration tests" ON)
option(MSS_ENABLE_MPV "Compile the libmpv playback engine" ON)
option(MSS_ENABLE_FFMPEG "Compile the FFmpeg probe/thumbnail backend" ON)
option(MSS_STATIC_QT "Link Qt statically (requires a static Qt build)" OFF)
option(MSS_PORTABLE "Portable layout: settings live next to the executable" OFF)
option(MSS_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)

set(MSS_FFMPEG_DIR "" CACHE PATH "Directory containing ffmpeg/ffprobe executables to embed")
