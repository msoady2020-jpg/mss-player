#pragma once

#include <string>

namespace mss::app {

// Proves the video chain end to end without a window or a GPU: create an
// offscreen OpenGL context, give mpv a render context, play the file, draw one
// frame into a framebuffer and read the pixels back. Audio-only playback and a
// black picture are exactly what this distinguishes.
int runRenderCheck(const std::string& file);

}  // namespace mss::app
