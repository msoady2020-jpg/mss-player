#include "ui/player/SeekBar.h"

#include <QMouseEvent>
#include <QPainter>
#include <QToolTip>

#include "mss/core/Str.h"
#include "ui/Theme.h"

namespace mss::ui {
namespace {
constexpr int kPreviewWidth = 148;
constexpr int kPreviewHeight = 84;
}

SeekBar::SeekBar(QWidget* parent) : QWidget(parent) {
    setMinimumHeight(22);
    setMouseTracking(true);
    setCursor(Qt::PointingHandCursor);
    setAttribute(Qt::WA_Hover, true);
}

void SeekBar::setDuration(double seconds) {
    const double value = std::max(0.0, seconds);
    if (qFuzzyCompare(value + 1.0, duration_ + 1.0)) return;
    duration_ = value;
    update();
}

void SeekBar::setPosition(double seconds) {
    if (dragging_) return;
    const double value = std::max(0.0, seconds);
    // A paused bar was still being repainted on every snapshot with the same
    // numbers in it.
    if (qFuzzyCompare(value + 1.0, position_ + 1.0)) return;
    position_ = value;
    update();
}

void SeekBar::setBuffered(double seconds) {
    const double value = std::max(0.0, seconds);
    if (qFuzzyCompare(value + 1.0, buffered_ + 1.0)) return;
    buffered_ = value;
    update();
}

void SeekBar::setLoopRange(std::optional<double> a, std::optional<double> b) {
    loopA_ = a;
    loopB_ = b;
    update();
}

void SeekBar::setChapters(const std::vector<Chapter>& chapters) {
    chapters_ = chapters;
    update();
}

void SeekBar::setPreviewProvider(std::function<QPixmap(double)> provider) { preview_ = std::move(provider); }

void SeekBar::setSeekEnabled(bool enabled) {
    enabled_ = enabled;
    setCursor(enabled ? Qt::PointingHandCursor : Qt::ArrowCursor);
}

void SeekBar::resizeEvent(QResizeEvent*) { update(); }

double SeekBar::timeAt(int x) const {
    if (duration_ <= 0.0) return 0.0;
    const double ratio = std::min(1.0, std::max(0.0, static_cast<double>(x) / std::max(1, width())));
    return ratio * duration_;
}

int SeekBar::xAt(double seconds) const {
    if (duration_ <= 0.0) return 0;
    return static_cast<int>(std::min(1.0, std::max(0.0, seconds / duration_)) * width());
}

void SeekBar::updateHover(const QPoint& pos) {
    hoverTime_ = timeAt(pos.x());
    hover_ = true;
    if (preview_ && duration_ > 0.0) {
        previewPixmap_ = preview_(hoverTime_);
    } else {
        previewPixmap_ = QPixmap();
    }
    emit hoverTime(hoverTime_);
    update();
}

void SeekBar::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, false);
    const auto& colors = Theme::instance().colors();

    const int centerY = height() / 2;
    const int trackHeight = hover_ || dragging_ ? 5 : 3;
    const QRect track(0, centerY - trackHeight / 2, width(), trackHeight);

    painter.fillRect(track, QColor(255, 255, 255, 38));
    if (duration_ > 0.0 && buffered_ > 0.0) {
        painter.fillRect(QRect(0, track.top(), xAt(buffered_), trackHeight), QColor(255, 255, 255, 56));
    }

    // Chapters as small ticks on the track.
    for (const auto& chapter : chapters_) {
        if (chapter.startSec <= 0.0) continue;
        painter.fillRect(QRect(xAt(chapter.startSec), track.top() - 2, 1, trackHeight + 4), colors.line2);
    }

    const double shown = dragging_ ? std::max(0.0, scrubPosition_) : position_;
    painter.fillRect(QRect(0, track.top(), xAt(shown), trackHeight), colors.amber);

    if (loopA_.has_value()) {
        const int a = xAt(*loopA_);
        const int b = loopB_.has_value() ? xAt(*loopB_) : xAt(shown);
        QColor loop(224, 163, 62, 60);
        painter.fillRect(QRect(a, track.top() - 1, std::max(0, b - a), trackHeight + 2), loop);
        painter.fillRect(QRect(a, track.top() - 2, 1, trackHeight + 4), colors.amber);
        if (loopB_.has_value()) painter.fillRect(QRect(b, track.top() - 2, 1, trackHeight + 4), colors.amber);
    }

    const int handleX = xAt(shown);
    painter.fillRect(QRect(handleX - 1, centerY - 6, 3, 12), colors.amber);

    if (hover_ && duration_ > 0.0) {
        const int boxWidth = kPreviewWidth;
        const int boxHeight = kPreviewHeight + 18;
        int boxX = std::min(std::max(0, handleX - boxWidth / 2), width() - boxWidth);
        int boxY = -boxHeight - 6;
        if (boxY < -boxHeight) boxY = -boxHeight - 6;
        const QRect box(boxX, std::max(-boxHeight - 2, boxY), boxWidth, boxHeight);

        painter.fillRect(box, QColor(8, 9, 11, 240));
        painter.setPen(QPen(colors.line2));
        painter.drawRect(box);
        if (!previewPixmap_.isNull()) {
            painter.drawPixmap(QRect(box.left() + 1, box.top() + 1, boxWidth - 2, kPreviewHeight),
                               previewPixmap_.scaled(boxWidth - 2, kPreviewHeight, Qt::KeepAspectRatioByExpanding,
                                                     Qt::SmoothTransformation));
        } else {
            painter.setPen(colors.mut2);
            painter.setFont(Theme::instance().monoFont(9));
            painter.drawText(QRect(box.left(), box.top(), box.width(), kPreviewHeight), Qt::AlignCenter,
                             QStringLiteral("—"));
        }
        painter.setPen(colors.amber);
        painter.setFont(Theme::instance().monoFont(10));
        painter.drawText(QRect(box.left(), box.bottom() - 17, box.width(), 16), Qt::AlignCenter,
                         QString::fromStdString(str::formatClock(hoverTime_, duration_ >= 3600.0)));
    }
}

void SeekBar::mousePressEvent(QMouseEvent* event) {
    if (!enabled_ || duration_ <= 0.0 || event->button() != Qt::LeftButton) return;
    dragging_ = true;
    scrubPosition_ = timeAt(static_cast<int>(event->position().x()));
    emit scrubStarted();
    update();
}

void SeekBar::mouseMoveEvent(QMouseEvent* event) {
    updateHover(event->position().toPoint());
    if (!dragging_) return;
    scrubPosition_ = timeAt(static_cast<int>(event->position().x()));
    update();
}

void SeekBar::mouseReleaseEvent(QMouseEvent* event) {
    if (!dragging_) return;
    dragging_ = false;
    const double target = timeAt(static_cast<int>(event->position().x()));
    scrubPosition_ = -1.0;
    position_ = target;
    emit scrubFinished(target);
    emit seekRequested(target);
    update();
}

void SeekBar::leaveEvent(QEvent*) {
    hover_ = false;
    hoverTime_ = -1.0;
    previewPixmap_ = QPixmap();
    update();
}

}  // namespace mss::ui
