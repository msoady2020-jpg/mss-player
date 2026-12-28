#include "ui/player/SubtitleOverlay.h"

#include <QFontMetrics>
#include <QPainter>
#include <QPainterPath>

#include "mss/core/Str.h"
#include "mss/subtitle/SubtitleParser.h"
#include "ui/Theme.h"

namespace mss::ui {

SubtitleOverlay::SubtitleOverlay(QWidget* parent) : QWidget(parent) {
    setAttribute(Qt::WA_TransparentForMouseEvents, true);
    setAttribute(Qt::WA_NoSystemBackground, true);
    setAttribute(Qt::WA_TranslucentBackground, true);
}

void SubtitleOverlay::setPrimaryTrack(const std::vector<SubtitleCue>& cues, double delaySec) {
    primary_ = cues;
    primaryDelay_ = delaySec;
    update();
}

void SubtitleOverlay::setSecondaryTrack(const std::vector<SubtitleCue>& cues, double delaySec) {
    secondary_ = cues;
    secondaryDelay_ = delaySec;
    update();
}

void SubtitleOverlay::clearTracks() {
    primary_.clear();
    secondary_.clear();
    update();
}

void SubtitleOverlay::setStyle(const SubtitleStyle& style) {
    style_ = style;
    update();
}

void SubtitleOverlay::setPosition(double seconds) {
    // This is the widest widget on the player: a transparent sheet over the whole
    // picture, so every update() repaints all of it on top of the video. It was
    // being asked to repaint on every snapshot - twenty to fifty times a second -
    // to show text that changes every second or two. Ten times a second is enough
    // for a subtitle to land on time, and a seek still repaints immediately.
    const bool jumped = std::abs(seconds - position_) > 0.75;
    position_ = seconds;
    if (jumped || !lastPaint_.isValid() || lastPaint_.elapsed() >= 100) {
        lastPaint_.restart();
        update();
    }
}

void SubtitleOverlay::setContentRect(const QRect& rect) {
    contentRect_ = rect;
    update();
}

void SubtitleOverlay::setEnabled(bool enabled) {
    enabled_ = enabled;
    update();
}

bool SubtitleOverlay::hasCues() const { return !primary_.empty() || !secondary_.empty(); }

Qt::LayoutDirection SubtitleOverlay::directionFor(const QString& text, const SubtitleCue& cue) const {
    if (style_.direction == "rtl") return Qt::RightToLeft;
    if (style_.direction == "ltr") return Qt::LeftToRight;
    if (!cue.style.align.empty()) {
        if (cue.style.align == "left") return Qt::LeftToRight;
        if (cue.style.align == "right") return Qt::RightToLeft;
    }
    return str::isRtlText(text.toStdString()) ? Qt::RightToLeft : Qt::LeftToRight;
}

void SubtitleOverlay::paintEvent(QPaintEvent*) {
    if (!enabled_ || !isVisible()) return;
    const auto active = sub::cuesAt(primary_, position_, primaryDelay_, 2);
    const auto second = sub::cuesAt(secondary_, position_, secondaryDelay_, 2);
    if (active.empty() && second.empty()) return;

    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);

    QRect area = contentRect_.isValid() && contentRect_.width() > 0 ? contentRect_ : rect();
    int lineIndex = 0;
    for (const SubtitleCue* cue : active) {
        if (!cue) continue;
        drawCue(painter, *cue, area, lineIndex++, false);
    }
    for (const SubtitleCue* cue : second) {
        if (!cue) continue;
        drawCue(painter, *cue, area, lineIndex++, true);
    }
}

void SubtitleOverlay::drawCue(QPainter& painter, const SubtitleCue& cue, const QRect& area, int lineIndex,
                              bool secondary) {
    // Subtitle size is authored against a 1080p frame, then scaled to the video.
    const double scale = std::max(0.4, area.height() / 1080.0);
    const int pixelSize = std::max(12, static_cast<int>(style_.size * scale * (secondary ? 0.82 : 1.0)));
    const double offset = style_.offset * scale + lineIndex * (pixelSize * 1.35);

    QFont font = Theme::instance().uiFont(pixelSize, style_.bold ? QFont::Bold : QFont::Medium);
    if (style_.direction == "rtl" || str::isRtlText(cue.text)) {
        font.setFamily(QStringLiteral("IBM Plex Sans Arabic"));
    }
    painter.setFont(font);

    QFontMetrics metrics(font);
    const int maxWidth = static_cast<int>(area.width() * 0.86);
    QStringList lines;
    for (const auto& raw : QString::fromStdString(cue.text).split(QLatin1Char('\n'))) {
        const QString wrapped = metrics.elidedText(raw, Qt::ElideRight, maxWidth);
        lines.append(wrapped);
    }
    const int lineHeight = metrics.height();
    const int blockHeight = lineHeight * lines.size();
    const int blockWidth = std::min(maxWidth, metrics.horizontalAdvance(lines.isEmpty() ? QString() : lines.at(0)) + 20);
    const int blockX = area.center().x() - blockWidth / 2;
    const int blockY = area.bottom() - static_cast<int>(offset) - blockHeight;

    if (style_.backgroundOpacity > 0.01) {
        painter.setPen(Qt::NoPen);
        QColor background(0, 0, 0);
        background.setAlphaF(style_.backgroundOpacity);
        painter.setBrush(background);
        painter.drawRect(QRect(blockX - 6, blockY - 4, blockWidth + 12, blockHeight + 8));
    }

    QColor color(style_.color.c_str());
    if (!cue.style.color.empty() && cue.style.color.size() == 7) color = QColor(QString::fromStdString(cue.style.color));

    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines.at(i);
        const QRect lineRect(blockX, blockY + i * lineHeight, blockWidth, lineHeight);
        const Qt::LayoutDirection direction = directionFor(line, cue);
        const int flags = Qt::AlignHCenter | Qt::AlignVCenter | (direction == Qt::RightToLeft ? Qt::TextForceRightToLeft : Qt::TextForceLeftToRight);

        if (style_.shadow) {
            painter.setPen(QColor(0, 0, 0, 190));
            painter.drawText(lineRect.translated(0, 2), flags, line);
        }
        if (style_.outline > 0) {
            QPainterPath path;
            path.addText(lineRect.x() + (lineRect.width() - metrics.horizontalAdvance(line)) / 2.0,
                         lineRect.y() + metrics.ascent(), font, line);
            QPen pen(QColor(0, 0, 0, 235));
            pen.setWidthF(std::max(1.0, style_.outline * scale * 0.9));
            pen.setJoinStyle(Qt::RoundJoin);
            painter.strokePath(path, pen);
            painter.fillPath(path, color);
        } else {
            painter.setPen(color);
            painter.drawText(lineRect, flags, line);
        }
    }
}

}  // namespace mss::ui
