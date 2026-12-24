#pragma once

#include <QOpenGLWidget>

#include "mss/core/Types.h"

struct mpv_handle;
struct mpv_render_context;

namespace mss::ui {

// Video output. Preferred path: libmpv's render API drawing into this widget's
// OpenGL framebuffer, which keeps Qt overlays (HUD, subtitles) on top of the
// picture. If the runtime has no render API, it falls back to embedding mpv's
// own window into a child surface and reports that through usingRenderApi().
class MpvVideoWidget : public QOpenGLWidget {
    Q_OBJECT
public:
    explicit MpvVideoWidget(QWidget* parent = nullptr);
    ~MpvVideoWidget() override;

    void attach(void* mpvHandle);
    void detach();
    void setFitMode(FitMode fit, double zoom);
    [[nodiscard]] bool usingRenderApi() const { return renderContext_ != nullptr; }
    [[nodiscard]] bool ready() const { return ready_; }
    void setPlaceholderText(const QString& text);

signals:
    void frameReady();

protected:
    void initializeGL() override;
    void paintGL() override;
    void resizeGL(int width, int height) override;
    void showEvent(QShowEvent* event) override;

private slots:
    void onMpvUpdate();

private:
    void setupRenderContext();
    void teardownRenderContext();

    void* mpv_ = nullptr;
    mpv_render_context* renderContext_ = nullptr;
    bool ready_ = false;
    bool fallbackEmbedded_ = false;
    int paintedFrames_ = 0;
    QString placeholder_;
    FitMode fit_ = FitMode::Contain;
    double zoom_ = 1.0;
};

}  // namespace mss::ui
