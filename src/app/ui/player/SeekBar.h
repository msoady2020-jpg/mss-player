#pragma once

#include <QWidget>
#include <functional>
#include <optional>
#include <vector>

#include "mss/core/Types.h"

namespace mss::ui {

// Timeline with buffered range, A-B loop markers, chapter ticks and a hover
// preview thumbnail. Scrubbing is optimistic: the position updates locally while
// dragging and one seek is issued on release, which avoids flooding libmpv.
class SeekBar : public QWidget {
    Q_OBJECT
public:
    explicit SeekBar(QWidget* parent = nullptr);

    void setDuration(double seconds);
    void setPosition(double seconds);
    void setBuffered(double seconds);
    void setLoopRange(std::optional<double> a, std::optional<double> b);
    void setChapters(const std::vector<Chapter>& chapters);
    void setPreviewProvider(std::function<QPixmap(double)> provider);
    void setSeekEnabled(bool enabled);
    [[nodiscard]] double position() const { return position_; }

signals:
    void seekRequested(double seconds);
    void scrubStarted();
    void scrubFinished(double seconds);
    void hoverTime(double seconds);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    [[nodiscard]] double timeAt(int x) const;
    [[nodiscard]] int xAt(double seconds) const;
    void updateHover(const QPoint& pos);

    double duration_ = 0.0;
    double position_ = 0.0;
    double buffered_ = 0.0;
    double scrubPosition_ = -1.0;
    std::optional<double> loopA_;
    std::optional<double> loopB_;
    std::vector<Chapter> chapters_;
    std::function<QPixmap(double)> preview_;
    QPixmap previewPixmap_;
    double hoverTime_ = -1.0;
    bool hover_ = false;
    bool dragging_ = false;
    bool enabled_ = true;
};

}  // namespace mss::ui
