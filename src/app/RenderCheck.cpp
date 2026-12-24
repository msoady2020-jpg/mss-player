// The widget path (QOpenGLWidget + mpv render API) cannot be exercised on a
// machine without a display, which is why "audio plays, no picture" reached a
// user instead of a test. This does the same four steps offscreen: current GL
// context, mpv render context, draw a frame into an FBO, read the pixels.

#include "RenderCheck.h"

#include <chrono>
#include <cstdio>
#include <cstdint>
#include <string>
#include <thread>
#include <vector>

#include <mpv/client.h>
#include <mpv/render_gl.h>

#include <QOffscreenSurface>
#include <QOpenGLContext>
#include <QOpenGLExtraFunctions>
#include <QSurfaceFormat>

#include "mss/core/Log.h"
#include "mss/media/MpvLibrary.h"

namespace mss::app {
namespace {

constexpr int kWidth = 640;
constexpr int kHeight = 360;

void report(const std::string& line) {
    std::printf("RENDER %s\n", line.c_str());
    std::fflush(stdout);
    logInfo("render-check", line);
}

void* qtProcAddress(void* context, const char* name) {
    auto* ctx = static_cast<QOpenGLContext*>(context);
    return ctx ? reinterpret_cast<void*>(ctx->getProcAddress(name)) : nullptr;
}

}  // namespace

int runRenderCheck(const std::string& file) {
    auto& lib = media::MpvLibrary::instance();
    if (!lib.load()) {
        report("load-failed " + lib.error());
        return 3;
    }
    if (!lib.hasRenderApi()) {
        report("no-render-api");
        return 3;
    }

    QSurfaceFormat format;
    format.setRenderableType(QSurfaceFormat::OpenGL);
    format.setVersion(3, 3);
    format.setProfile(QSurfaceFormat::CoreProfile);
    format.setDepthBufferSize(0);
    format.setStencilBufferSize(0);

    QOffscreenSurface surface;
    surface.setFormat(format);
    surface.create();
    if (!surface.isValid()) {
        report("offscreen-surface-invalid");
        return 4;
    }
    QOpenGLContext ctx;
    ctx.setFormat(format);
    if (!ctx.create()) {
        report("gl-context-create-failed");
        return 4;
    }
    if (!ctx.makeCurrent(&surface)) {
        report("gl-make-current-failed");
        return 4;
    }
    QOpenGLExtraFunctions* gl = ctx.extraFunctions();
    if (!gl) {
        report("no-gl-functions");
        return 4;
    }
    gl->initializeOpenGLFunctions();
    const auto* version = reinterpret_cast<const char*>(gl->glGetString(GL_VERSION));
    report(std::string("gl ") + (version ? version : "unknown"));

    mpv_handle* mpv = lib.create();
    if (!mpv) {
        report("mpv-create-failed");
        return 3;
    }
    lib.setOptionString(mpv, "vo", "libmpv");
    lib.setOptionString(mpv, "ao", "null");
    lib.setOptionString(mpv, "hwdec", "no");
    lib.setOptionString(mpv, "idle", "yes");
    lib.setOptionString(mpv, "terminal", "no");
    lib.setOptionString(mpv, "osc", "no");
    lib.requestLogMessages(mpv, "info");
    if (lib.initialize(mpv) < 0) {
        report("mpv-initialize-failed");
        return 3;
    }

    mpv_opengl_init_params glInit{};
    glInit.get_proc_address = &qtProcAddress;
    glInit.get_proc_address_ctx = &ctx;
    int advanced = 1;
    mpv_render_context* renderContext = nullptr;
    mpv_render_param createParams[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glInit},
        {MPV_RENDER_PARAM_ADVANCED_CONTROL, &advanced},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    const int rc = lib.renderContextCreate(&renderContext, mpv, createParams);
    if (rc < 0) {
        report(std::string("render-context-failed ") + lib.errorString(rc));
        return 5;
    }
    report("render-context-ready");

    GLuint texture = 0;
    gl->glGenTextures(1, &texture);
    gl->glBindTexture(GL_TEXTURE_2D, texture);
    gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, kWidth, kHeight, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    GLuint framebuffer = 0;
    gl->glGenFramebuffers(1, &framebuffer);
    gl->glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    gl->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    if (gl->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        report("framebuffer-incomplete");
        return 4;
    }

    const char* loadCommand[] = {"loadfile", file.c_str(), nullptr};
    if (lib.command(mpv, loadCommand) < 0) {
        report("loadfile-failed");
        return 6;
    }

    int frames = 0;
    int64_t litPixels = 0;
    for (int attempt = 0; attempt < 600; ++attempt) {
        const uint64_t flags = lib.renderContextUpdate(renderContext);
        if ((flags & MPV_RENDER_UPDATE_FRAME) != 0) {
            mpv_opengl_fbo fboParam{};
            fboParam.fbo = static_cast<int>(framebuffer);
            fboParam.w = kWidth;
            fboParam.h = kHeight;
            int flip = 1;
            mpv_render_param renderParams[] = {
                {MPV_RENDER_PARAM_OPENGL_FBO, &fboParam},
                {MPV_RENDER_PARAM_FLIP_Y, &flip},
                {MPV_RENDER_PARAM_INVALID, nullptr},
            };
            if (lib.renderContextRender(renderContext, renderParams) >= 0) {
                ++frames;
                std::vector<unsigned char> pixels(static_cast<size_t>(kWidth) * kHeight * 4, 0);
                gl->glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
                gl->glReadPixels(0, 0, kWidth, kHeight, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
                litPixels = 0;
                for (size_t i = 0; i + 3 < pixels.size(); i += 4) {
                    if (pixels[i] > 16 || pixels[i + 1] > 16 || pixels[i + 2] > 16) ++litPixels;
                }
                if (litPixels > (static_cast<int64_t>(kWidth) * kHeight) / 100) break;
            }
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(50));
    }

    const int64_t total = static_cast<int64_t>(kWidth) * kHeight;
    report("frames=" + std::to_string(frames) + " lit=" + std::to_string(litPixels) + "/" + std::to_string(total));

    gl->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    gl->glDeleteFramebuffers(1, &framebuffer);
    gl->glDeleteTextures(1, &texture);
    lib.renderContextFree(renderContext);
    ctx.doneCurrent();
    lib.terminateDestroy(mpv);

    if (frames == 0) {
        report("result=no-frames");
        return 7;
    }
    if (litPixels <= total / 100) {
        report("result=black");
        return 8;
    }
    report("result=picture");
    return 0;
}

}  // namespace mss::app
