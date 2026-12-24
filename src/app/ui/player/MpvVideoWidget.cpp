#include "ui/player/MpvVideoWidget.h"

#include <mpv/client.h>
#include <mpv/render_gl.h>

#include <QOpenGLContext>
#include <QOpenGLFunctions>
#include <QPainter>
#include <QTimer>

#include "Application.h"
#include "Diagnostics.h"
#include "mss/core/Log.h"
#include "mss/media/RenderGeometry.h"
#include "mss/media/MpvLibrary.h"
#include "ui/Theme.h"

namespace mss::ui {
namespace {

void* getProcAddress(void* context, const char* name) {
    auto* qtContext = static_cast<QOpenGLContext*>(context);
    if (!qtContext) return nullptr;
    return reinterpret_cast<void*>(qtContext->getProcAddress(name));
}

QString videoFailureText(const QString& reason) {
    auto& app = mss::app::Application::instance();
    return app.text("videoFail") + QStringLiteral("\n") + app.text("videoFailBody").arg(reason);
}

void ignoreRenderUpdate(void*) {}

void onMpvRenderUpdate(void* data) {
    auto* widget = static_cast<MpvVideoWidget*>(data);
    if (!widget) return;
    QMetaObject::invokeMethod(widget, "onMpvUpdate", Qt::QueuedConnection);
}

}  // namespace

MpvVideoWidget::MpvVideoWidget(QWidget* parent) : QOpenGLWidget(parent) {
    setAttribute(Qt::WA_OpaquePaintEvent, true);
    setAutoFillBackground(false);
    setMouseTracking(true);
    setFocusPolicy(Qt::NoFocus);
}

MpvVideoWidget::~MpvVideoWidget() { detach(); }

void MpvVideoWidget::attach(void* mpvHandle) {
    detach();
    mpv_ = mpvHandle;
    if (!mpv_) return;
    if (isValid()) setupRenderContext();
}

void MpvVideoWidget::detach() {
    teardownRenderContext();
    mpv_ = nullptr;
    fallbackEmbedded_ = false;
    ready_ = false;
    update();
}

void MpvVideoWidget::setPlaceholderText(const QString& text) {
    placeholder_ = text;
    update();
}

void MpvVideoWidget::setFitMode(FitMode fit, double zoom) {
    fit_ = fit;
    zoom_ = zoom;
    update();
}

void MpvVideoWidget::showEvent(QShowEvent* event) {
    QOpenGLWidget::showEvent(event);
    if (!renderContext_ && mpv_ && !media::MpvLibrary::instance().hasRenderApi() && !fallbackEmbedded_) {
        // Fallback: let mpv draw into this widget's native window.
        auto& lib = media::MpvLibrary::instance();
        const auto winId = static_cast<int64_t>(this->winId());
        // vo=libmpv means "draw into a render context". With no render API there
        // is no context to draw into, so the fallback has to give mpv its own
        // output and a window handle, or the app plays sound into an empty box.
        lib.setPropertyString(static_cast<mpv_handle*>(mpv_), "vo", "gpu");
        if (lib.setPropertyString(static_cast<mpv_handle*>(mpv_), "wid", std::to_string(winId).c_str()) >= 0) {
            fallbackEmbedded_ = true;
            ready_ = true;
            logWarn("video", "render API unavailable; switched vo to gpu and embedded the window");
        }
    }
}

void MpvVideoWidget::initializeGL() {
    QOpenGLWidget::initializeGL();
    if (mpv_) setupRenderContext();
}

void MpvVideoWidget::setupRenderContext() {
    auto& lib = media::MpvLibrary::instance();
    if (!mpv_ || renderContext_ || !lib.hasRenderApi()) return;
    if (!context()) return;

    // mpv_render_context_create needs the OpenGL context this widget will draw
    // with to be current on the calling thread. attach() runs from a button
    // handler, where it is not, and a render context created without it draws
    // into nothing: audio plays and the picture never arrives. Inside
    // initializeGL the context is already current, so only switch when needed.
    const bool current = QOpenGLContext::currentContext() == context();
    bool switched = false;
    if (!current) {
        // makeCurrent() returns void in Qt 6, so the only proof it worked is
        // asking which context is current afterwards.
        makeCurrent();
        switched = QOpenGLContext::currentContext() == context();
        if (!switched) {
            logError("video", "cannot make the widget's OpenGL context current; no render context");
            setPlaceholderText(
                videoFailureText(QStringLiteral("the widget's OpenGL context could not be made current")));
            return;
        }
    }

    mpv_opengl_init_params glInit{};
    glInit.get_proc_address = &getProcAddress;
    glInit.get_proc_address_ctx = context();

    int advanced = 1;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_API_TYPE, const_cast<char*>(MPV_RENDER_API_TYPE_OPENGL)},
        {MPV_RENDER_PARAM_OPENGL_INIT_PARAMS, &glInit},
        {MPV_RENDER_PARAM_ADVANCED_CONTROL, &advanced},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    const int rc = lib.renderContextCreate(&renderContext_, static_cast<mpv_handle*>(mpv_), params);
    if (switched) doneCurrent();
    if (rc < 0) {
        renderContext_ = nullptr;
        const std::string reason = lib.errorString(rc);
        logError("video", "mpv render context creation failed: " + reason);
        mss::diag::note("video: render context failed: " + reason);
        // A blank rectangle is what sent the user looking for a crash. Say it.
        setPlaceholderText(videoFailureText(QString::fromStdString(reason)));
        return;
    }
    lib.renderContextSetUpdateCallback(renderContext_, &onMpvRenderUpdate, this);
    ready_ = true;
    logInfo("video", "mpv OpenGL render context ready (GL context " +
                         std::string(switched ? "made current" : "already current") + ")");
}

void MpvVideoWidget::teardownRenderContext() {
    auto& lib = media::MpvLibrary::instance();
    if (renderContext_) {
        // mpv keeps calling this from its own thread until it is told to stop;
        // point it at a no-op first so a frame arriving during teardown cannot
        // reach a widget that is being destroyed.
        if (lib.renderContextSetUpdateCallback) {
            lib.renderContextSetUpdateCallback(renderContext_, &ignoreRenderUpdate, nullptr);
        }
        if (lib.renderContextFree) {
            makeCurrent();
            lib.renderContextFree(renderContext_);
            doneCurrent();
        }
    }
    renderContext_ = nullptr;
}

void MpvVideoWidget::resizeGL(int width, int height) {
    QOpenGLWidget::resizeGL(width, height);
    // Repaint now, at the new size. Waiting for mpv's next frame update is what
    // left the picture at the size of the widget's first paint - half the stage
    // black - and a paused file would never correct it.
    if (renderContext_) update();
}

void MpvVideoWidget::onMpvUpdate() {
    if (!renderContext_) return;
    const uint64_t flags = media::MpvLibrary::instance().renderContextUpdate(renderContext_);
    if (flags & MPV_RENDER_UPDATE_FRAME) update();
}

void MpvVideoWidget::paintGL() {
    if (!renderContext_) {
        QPainter painter(this);
        painter.fillRect(rect(), Theme::instance().colors().ink);
        if (!placeholder_.isEmpty()) {
            painter.setPen(Theme::instance().colors().mut2);
            painter.setFont(Theme::instance().monoFont(10));
            painter.drawText(rect().adjusted(24, 24, -24, -24), Qt::AlignCenter | Qt::TextWordWrap, placeholder_);
        }
        return;
    }

    auto& lib = media::MpvLibrary::instance();
    const media::FrameSize target = media::fboSizeFor(this->width(), this->height(), devicePixelRatioF());
    const int width = target.width;
    const int height = target.height;

    mpv_opengl_fbo fbo{};
    fbo.fbo = static_cast<int>(defaultFramebufferObject());
    fbo.w = width;
    fbo.h = height;
    int flipY = 1;
    mpv_render_param params[] = {
        {MPV_RENDER_PARAM_OPENGL_FBO, &fbo},
        {MPV_RENDER_PARAM_FLIP_Y, &flipY},
        {MPV_RENDER_PARAM_INVALID, nullptr},
    };
    lib.renderContextRender(renderContext_, params);
    lib.renderContextReportSwap(renderContext_);
    // Three lines are enough to prove the chain works; a log that never shows
    // them is the proof it does not.
    if (paintedFrames_ < 3) {
        ++paintedFrames_;
        logInfo("video", "painted frame " + std::to_string(paintedFrames_) + " into fbo " +
                             std::to_string(fbo.fbo) + " (" + std::to_string(width) + "x" +
                             std::to_string(height) + ")");
    }
    emit frameReady();
}

}  // namespace mss::ui
