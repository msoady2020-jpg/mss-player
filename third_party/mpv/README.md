# libmpv client headers (vendored)

`include/mpv/client.h`, `render.h` and `render_gl.h` are copied unmodified from the mpv project
(https://github.com/mpv-player/mpv, `include/mpv/`). They carry their own permissive licence notice
(see the header of each file). Only the headers are vendored; the libmpv runtime DLL is supplied at
build/runtime by the developer or the packaging step.
