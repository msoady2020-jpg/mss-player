#pragma once

#include <QWidget>
#include <QElapsedTimer>
#include <vector>

#include "mss/core/Types.h"

namespace mss::ui {

// Draws the active subtitle cues over the video. Handles the reference style
// (size, colour, outline, shadow, background, offset), RTL text, dual tracks and
// per-cue ASS alignment. Qt shapes Arabic through HarfBuzz; the core shaper is
// used when a cue arrives already in presentation form.
class SubtitleOverlay : public QWidget {
    Q_OBJECT
public:
    explicit SubtitleOverlay(QWidget* parent = nullptr);

    void setPrimaryTrack(const std::vector<SubtitleCue>& cues, double delaySec);
    void setSecondaryTrack(const std::vector<SubtitleCue>& cues, double delaySec);
    void clearTracks();
    void setStyle(const SubtitleStyle& style);
    void setPosition(double seconds);
    void setContentRect(const QRect& rect);   // the letterboxed video area
    void setEnabled(bool enabled);

    [[nodiscard]] bool hasCues() const;

protected:
    void paintEvent(QPaintEvent* event) override;

private:
    void drawCue(QPainter& painter, const SubtitleCue& cue, const QRect& area, int lineIndex, bool secondary);
    [[nodiscard]] Qt::LayoutDirection directionFor(const QString& text, const SubtitleCue& cue) const;

    std::vector<SubtitleCue> primary_;
    std::vector<SubtitleCue> secondary_;
    double primaryDelay_ = 0.0;
    double secondaryDelay_ = 0.0;
    SubtitleStyle style_;
    double position_ = 0.0;
    // Repaints are held to ten a second while playing; see setPosition.
    QElapsedTimer lastPaint_;
    QRect contentRect_;
    bool enabled_ = true;
};

}  // namespace mss::ui
