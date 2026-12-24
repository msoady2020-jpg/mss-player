#pragma once

namespace mss::media {

// Size of the framebuffer mpv is asked to draw into, in device pixels.
struct FrameSize {
    int width = 1;
    int height = 1;
};

// The video widget's size times the device pixel ratio, never smaller than one
// pixel. Kept out of the widget so the "does the framebuffer follow the widget"
// rule can be tested without an OpenGL context: a frame drawn at the size the
// widget had before its final layout is the bug that left half the stage black.
FrameSize fboSizeFor(int widgetWidth, int widgetHeight, double devicePixelRatio);

}  // namespace mss::media
