#pragma once

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>

class QPainter;
class QRectF;

namespace mss::ui {

// Icons are the same 44 glyphs the React prototype used, shipped as SVG and
// tinted at paint time so one asset works in every state colour.
class Icon {
public:
    static QPixmap pixmap(const QString& name, int size, const QColor& color, qreal dpr = 0.0);
    static QIcon icon(const QString& name, int size, const QColor& color);
    static void paint(QPainter& painter, const QString& name, const QRectF& rect, const QColor& color);
    static void paintMark(QPainter& painter, const QRectF& rect, const QColor& color);
    static bool exists(const QString& name);
};

}  // namespace mss::ui
